#include "search_internal.h"

#include <assert.h>
#include <string.h>

#include "zug/bitboard.h"
#include "zug/eval.h"
#include "zug/hash.h"
#include "zug/legal.h"
#include "zug/movegen.h"
#include "zug/repetition.h"
#include "zug/time.h"
#include "zug/types.h"

/* The worker frame bound covers the deepest full-width node, the bounded
 * qsearch, checked-frontier recursion, and its frontier leaf. */
enum {
    ZUG_QSEARCH_MAX_PLIES = 8,
    ZUG_SEARCH_MAX_FRAME_PLY =
        ZUG_SEARCH_MAX_DEPTH + 2 * ZUG_QSEARCH_MAX_PLIES + 2,
    ZUG_SEARCH_WORKSPACE_FRAME_COUNT = ZUG_SEARCH_MAX_FRAME_PLY + 1
};

typedef struct SearchWorkspace {
    ZugMove moves[ZUG_SEARCH_WORKSPACE_FRAME_COUNT][ZUG_MOVE_LIST_MAX];
} SearchWorkspace;

_Static_assert((int)ZUG_SEARCH_MAX_FRAME_PLY < (int)ZUG_HISTORY_MAX,
               "search workspace plies must fit in history");

static ZugMove *workspace_moves(SearchWorkspace *workspace, int ply)
{
    assert(workspace != NULL);
    assert(ply >= 0 && ply <= ZUG_SEARCH_MAX_FRAME_PLY);

    return workspace->moves[ply];
}

static bool search_run_enter(ZugSearchRun *run, uint64_t *nodes)
{
    ++*nodes;
    if (run == NULL) {
        return true;
    }
    ++run->visited;
    if ((run->control != NULL &&
         atomic_load_explicit(&run->control->stop_requested,
                              memory_order_relaxed)) ||
        (run->node_limit != 0 && run->visited >= run->node_limit) ||
        (run->time_budget_ms > 0 &&
         !(run->control != NULL && run->control->ponder &&
           !atomic_load_explicit(&run->control->ponderhit,
                                 memory_order_relaxed)) &&
         zug_time_monotonic_ms() - run->start_ms >= run->time_budget_ms)) {
        run->aborted = true;
        return false;
    }
    return true;
}

static bool root_move_allowed(const ZugSearchRun *run, ZugMove move)
{
    if (run == NULL || run->root_move_count == 0) {
        return true;
    }
    for (size_t i = 0; i < run->root_move_count; ++i) {
        if (run->root_moves[i] == move) {
            return true;
        }
    }
    return false;
}

/* Stored-value adjustment for mate scores (see the probe/store
 * comments below): a stored mate value is ply-independent
 * (±(ZUG_SEARCH_MATE - k) for mate distance k), converted to this
 * node's ply on probe. Non-mate values pass through unchanged. */
static int32_t tt_probe_value(int32_t value, int ply)
{
    if (value >= ZUG_SEARCH_MATE_BOUND) {
        return value - ply;
    }
    if (value <= -ZUG_SEARCH_MATE_BOUND) {
        return value + ply;
    }
    return value;
}

/* The inverse of tt_probe_value: a node's internal mate score
 * (±(ZUG_SEARCH_MATE - ply - k)) converted to the ply-independent
 * stored form. */
static int32_t tt_store_value(int32_t value, int ply)
{
    if (value >= ZUG_SEARCH_MATE_BOUND) {
        return value + ply;
    }
    if (value <= -ZUG_SEARCH_MATE_BOUND) {
        return value - ply;
    }
    return value;
}

/* Victim value of a capture for ordering, in the evaluation's piece
 * values (king excluded: the king is never captured). Only called on
 * captures; the lowest class covers an empty destination. En
 * passant's victim is the captured pawn, whose square is not the
 * destination. */
static int capture_victim_value(const ZugPosition *pos, ZugMove move)
{
    if (zug_move_kind(move) == ZUG_MOVE_KIND_EN_PASSANT) {
        return 100;
    }
    switch (zug_piece_type(pos->mailbox[zug_move_to(move)])) {
    case ZUG_QUEEN:
        return 900;
    case ZUG_ROOK:
        return 500;
    case ZUG_BISHOP:
        return 330;
    case ZUG_KNIGHT:
        return 320;
    case ZUG_PAWN:
        return 100;
    case ZUG_KING:
    case ZUG_PIECE_TYPE_NONE:
    case ZUG_PIECE_TYPE_COUNT:
        break; /* a king or an empty square: not a capturable victim */
    }
    return 0;
}

static void move_to_front(ZugMove *moves, size_t from, size_t to)
{
    ZugMove selected = moves[from];

    memmove(&moves[to + 1], &moves[to], (from - to) * sizeof(moves[0]));
    moves[to] = selected;
}

/* Reorder `moves[0..count)` in place: the TT move first (if present),
 * then captures ordered by victim value descending, then the remaining
 * quiets in generation order. Rotation keeps every class stable and
 * never emits a move twice. */
static size_t order_moves(const ZugPosition *pos, ZugMove *moves, size_t count,
                          ZugMove tt_move)
{
    static const int victim_values[] = {900, 500, 330, 320, 100};
    size_t next = 0;

    assert(pos != NULL);
    assert(moves != NULL);

    if (tt_move != ZUG_MOVE_NONE) {
        for (size_t i = 0; i < count; ++i) {
            if (moves[i] == tt_move) {
                move_to_front(moves, i, next++);
                break;
            }
        }
    }

    for (size_t v = 0; v < sizeof(victim_values) / sizeof(victim_values[0]);
         ++v) {
        size_t i = next;

        while (i < count) {
            if (zug_move_is_capture(pos, moves[i]) &&
                capture_victim_value(pos, moves[i]) == victim_values[v]) {
                move_to_front(moves, i, next++);
                i = next;
            } else {
                ++i;
            }
        }
    }

    return count;
}

static bool side_to_move_in_check(const ZugPosition *pos)
{
    ZugColor enemy = (ZugColor)(1 - pos->side_to_move);
    ZugSquare king_square =
        zug_bb_lsb(pos->pieces[ZUG_KING] & pos->colors[pos->side_to_move]);

    return zug_position_square_attacked(pos, king_square, enemy);
}

/* Evaluate a hard frontier leaf after a checked node exhausts its
 * bounded evasion budget. The checked node is still resolved through all
 * legal evasions; this finite approximation applies only to the child leaf. */
static int32_t qsearch_frontier_leaf_score(ZugPosition *pos, int ply,
                                           ZugHistory *history,
                                           SearchWorkspace *workspace,
                                           uint64_t *nodes, ZugSearchRun *run)
{
    ZugMove *moves = workspace_moves(workspace, ply);
    size_t count;

    if (!search_run_enter(run, nodes)) {
        return 0;
    }
    if (zug_is_repetition(history, pos->hash, 3)) {
        return 0;
    }

    count = zug_move_gen_legal(pos, moves, ZUG_MOVE_LIST_MAX);
    if (count == 0) {
        return side_to_move_in_check(pos) ? -(ZUG_SEARCH_MATE - ply) : 0;
    }

    if (side_to_move_in_check(pos)) {
        /* The bounded checked frontier has already searched all legal
         * evasions in its parent. Do not stand pat again at this leaf. */
        return 0;
    }

    {
        int32_t eval = zug_eval(pos);

        return (pos->side_to_move == ZUG_WHITE) ? eval : -eval;
    }
}

/* Evaluate one position at the bounded qsearch frontier. Checked
 * positions resolve legal evasions rather than standing pat; the budget
 * keeps this exceptional path finite. */
// NOLINTNEXTLINE(misc-no-recursion)
static int32_t qsearch_frontier_score(ZugPosition *pos, int ply,
                                      ZugHistory *history,
                                      SearchWorkspace *workspace,
                                      int checked_evasion_budget,
                                      uint64_t *nodes, ZugSearchRun *run)
{
    ZugMove *moves = workspace_moves(workspace, ply);
    size_t count;
    int32_t best;

    if (!search_run_enter(run, nodes)) {
        return 0;
    }
    if (zug_is_repetition(history, pos->hash, 3)) {
        return 0;
    }

    count = zug_move_gen_legal(pos, moves, ZUG_MOVE_LIST_MAX);
    if (count == 0) {
        return side_to_move_in_check(pos) ? -(ZUG_SEARCH_MATE - ply) : 0;
    }

    if (!side_to_move_in_check(pos)) {
        int32_t eval = zug_eval(pos);

        return (pos->side_to_move == ZUG_WHITE) ? eval : -eval;
    }

    best = -ZUG_SEARCH_INF;
    count = order_moves(pos, moves, count, ZUG_MOVE_NONE);
    for (size_t i = 0; i < count; ++i) {
        ZugUndo undo;
        bool pushed;
        int32_t score;

        zug_position_make(pos, moves[i], &undo);
        pushed = zug_history_push(history, pos->hash);
        if (checked_evasion_budget <= 0) {
            score = -qsearch_frontier_leaf_score(pos, ply + 1, history,
                                                 workspace, nodes, run);
        } else {
            score =
                -qsearch_frontier_score(pos, ply + 1, history, workspace,
                                        checked_evasion_budget - 1, nodes, run);
        }
        if (pushed) {
            zug_history_pop(history);
        }
        zug_position_unmake(pos, moves[i], &undo);
        if (run != NULL && run->aborted) {
            return 0;
        }

        if (score > best) {
            best = score;
        }
    }
    return best;
}

/* Capture-oriented leaf extension. Qsearch results are deliberately not
 * probed from or stored in the full-depth transposition table. Each qsearch
 * and checked-frontier entry is counted exactly once. */
// NOLINTNEXTLINE(misc-no-recursion)
static int32_t qsearch_node(ZugPosition *pos, int32_t alpha, int32_t beta,
                            int ply, int qply, ZugHistory *history,
                            SearchWorkspace *workspace, uint64_t *nodes,
                            ZugSearchRun *run)
{
    ZugMove *moves = workspace_moves(workspace, ply);
    size_t count;
    int32_t best;
    bool in_check;

    if (!search_run_enter(run, nodes)) {
        return 0;
    }

    if (zug_is_repetition(history, pos->hash, 3)) {
        return 0;
    }

    count = zug_move_gen_legal(pos, moves, ZUG_MOVE_LIST_MAX);
    if (count == 0) {
        return side_to_move_in_check(pos) ? -(ZUG_SEARCH_MATE - ply) : 0;
    }

    in_check = side_to_move_in_check(pos);
    best = -ZUG_SEARCH_INF;
    if (!in_check) {
        int32_t eval = zug_eval(pos);
        int32_t stand_pat = (pos->side_to_move == ZUG_WHITE) ? eval : -eval;

        best = stand_pat;
        if (stand_pat >= beta) {
            return stand_pat;
        }
        if (stand_pat > alpha) {
            alpha = stand_pat;
        }

        {
            size_t tactical_count = 0;

            for (size_t i = 0; i < count; ++i) {
                if (zug_move_is_capture(pos, moves[i]) ||
                    zug_move_kind(moves[i]) == ZUG_MOVE_KIND_PROMOTION) {
                    moves[tactical_count++] = moves[i];
                }
            }
            count = tactical_count;
        }
    }

    if (qply >= ZUG_QSEARCH_MAX_PLIES) {
        if (!in_check) {
            return best;
        }
        count = order_moves(pos, moves, count, ZUG_MOVE_NONE);
        for (size_t i = 0; i < count; ++i) {
            ZugUndo undo;
            int32_t score;
            bool pushed;

            zug_position_make(pos, moves[i], &undo);
            pushed = zug_history_push(history, pos->hash);
            score = -qsearch_frontier_score(pos, ply + 1, history, workspace,
                                            ZUG_QSEARCH_MAX_PLIES, nodes, run);
            if (pushed) {
                zug_history_pop(history);
            }
            zug_position_unmake(pos, moves[i], &undo);

            if (score > best) {
                best = score;
            }
            if (score > alpha) {
                alpha = score;
            }
            if (alpha >= beta) {
                return best;
            }
        }
        return best;
    }

    count = order_moves(pos, moves, count, ZUG_MOVE_NONE);
    for (size_t i = 0; i < count; ++i) {
        ZugUndo undo;
        int32_t score;
        bool pushed;

        zug_position_make(pos, moves[i], &undo);
        pushed = zug_history_push(history, pos->hash);
        score = -qsearch_node(pos, -beta, -alpha, ply + 1, qply + 1, history,
                              workspace, nodes, run);
        if (pushed) {
            zug_history_pop(history);
        }
        zug_position_unmake(pos, moves[i], &undo);
        if (run != NULL && run->aborted) {
            return 0;
        }

        if (score > best) {
            best = score;
        }
        if (score > alpha) {
            alpha = score;
        }
        if (alpha >= beta) {
            break;
        }
    }

    return best;
}

/* Negamax worker over the subtree below `pos` (a mutable working
 * copy). `pos->hash` is always the most recent entry of `history`
 * (the root's was placed by zug_history_init; every recursion pushes
 * the child's hash before descending and pops it after). Returns the
 * score from the perspective of pos->side_to_move and fills
 * *best_move_out with the best move found (ZUG_MOVE_NONE when the
 * node is a terminal leaf, a repetition draw, or a table cutoff).
 * *nodes is incremented exactly once per call, on entry, and never
 * influences the search decisions.
 *
 * Order of operations matters: repetition is checked first (it is
 * path-dependent, so the table cannot represent it and repetition
 * results are never stored); the table probe comes next; move
 * generation (which also detects checkmate/stalemate) precedes the
 * depth-0 leaf, so a mated side at depth 0 is scored as mated, never
 * by a direct static evaluation. Depth-0 leaves enter the private
 * qsearch worker after this full-width node has been counted.
 *
 * Recursion is deliberate and bounded by options->depth, asserted
 * <= ZUG_SEARCH_MAX_DEPTH; each level carries one
 * ZugMove[ZUG_MOVE_LIST_MAX] buffer (the perft pattern). */
static int32_t
// NOLINTNEXTLINE(misc-no-recursion)
search_node(ZugPosition *pos, int depth, int32_t alpha, int32_t beta, int ply,
            ZugHistory *history, ZugTranspositionTable *table,
            bool repetition_sensitive, SearchWorkspace *workspace,
            uint64_t *nodes, ZugSearchDebug *debug, ZugSearchRun *run,
            bool *repetition_out, ZugMove *best_move_out)
{
    ZugMove *moves = workspace_moves(workspace, ply);

    assert(repetition_out != NULL);
    *repetition_out = false;
    size_t count;
    ZugMove tt_move = ZUG_MOVE_NONE;
    int32_t best;
    int32_t alpha_at_entry;

    *best_move_out = ZUG_MOVE_NONE;
    if (!search_run_enter(run, nodes)) {
        return 0;
    }

    /* 1. Repetition: a draw is path-dependent, so it is checked
     * before the table and its result is never stored. */
    if (zug_is_repetition(history, pos->hash, 3)) {
        *repetition_out = true;
        return 0;
    }

    /* 2. Table probe. Stored mate values are ply-independent
     * (±(ZUG_SEARCH_MATE - k), see the store below) and are
     * re-adjusted to this node's ply before the bound comparisons; a
     * hit of sufficient depth is returned directly under its bound.
     * A line whose history contains a repeated position bypasses the
     * table because descendants are path-dependent even when this node
     * is not itself repeated. */
    if (table != NULL && depth > 0 && !repetition_sensitive) {
        ZugTTEntry entry;

        if (zug_tt_probe(table, pos->hash, &entry)) {
            if (entry.depth >= depth) {
                int32_t value = tt_probe_value(entry.value, ply);

                if (entry.flag == ZUG_TT_FLAG_EXACT) {
                    *best_move_out = entry.move;
                    return value;
                }
                if (entry.flag == ZUG_TT_FLAG_LOWER && value >= beta) {
                    *best_move_out = entry.move;
                    return value;
                }
                if (entry.flag == ZUG_TT_FLAG_UPPER && value <= alpha) {
                    *best_move_out = entry.move;
                    return value;
                }
            }
            if (entry.move != ZUG_MOVE_NONE) {
                tt_move = entry.move;
            }
        }
    } else if (table != NULL && depth > 0 && repetition_sensitive &&
               debug != NULL) {
        ++debug->repetition_sensitive_tt_bypasses;
    }

    /* 3. Move generation; a count of zero means checkmate (the king
     * is attacked) or stalemate, detected before the depth-0 leaf. */
    count = zug_move_gen_legal(pos, moves, ZUG_MOVE_LIST_MAX);
    if (count == 0) {
        ZugColor enemy = (ZugColor)(1 - pos->side_to_move);
        ZugSquare king_square =
            zug_bb_lsb(pos->pieces[ZUG_KING] & pos->colors[pos->side_to_move]);

        if (zug_position_square_attacked(pos, king_square, enemy)) {
            return -(ZUG_SEARCH_MATE - ply);
        }
        return 0;
    }

    /* 4. Leaf: extend through the private capture-oriented qsearch. */
    if (depth <= 0) {
        return qsearch_node(pos, alpha, beta, ply, 0, history, workspace, nodes,
                            run);
    }

    /* 5. Recursion over the ordered moves: the TT move first, then
     * captures by victim value, then quiets in generation order. The
     * strict > comparison keeps the FIRST move achieving the best
     * score, making the result deterministic and pinnable. */
    alpha_at_entry = alpha;
    best = -ZUG_SEARCH_INF;
    count = order_moves(pos, moves, count, tt_move);
    for (size_t i = 0; i < count; ++i) {
        ZugUndo undo;
        ZugMove child_best = ZUG_MOVE_NONE;
        int32_t score;
        bool pushed;
        bool child_repetition_sensitive;
        bool child_repetition = false;

        if (ply == 0 && !root_move_allowed(run, moves[i])) {
            continue;
        }
        zug_position_make(pos, moves[i], &undo);
        pushed = zug_history_push(history, pos->hash);
        child_repetition_sensitive =
            repetition_sensitive ||
            (pushed && zug_history_occurrences(history, pos->hash) >= 2);
        score = -search_node(
            pos, depth - 1, -beta, -alpha, ply + 1, history, table,
            child_repetition_sensitive, workspace, nodes, debug, run,
            &child_repetition, &child_best);
        if (pushed) {
            zug_history_pop(history);
        }
        zug_position_unmake(pos, moves[i], &undo);
        if (child_repetition) {
            *repetition_out = true;
        }

        if (score > best) {
            best = score;
            *best_move_out = moves[i];
        }
        if (score > alpha) {
            alpha = score;
        }
        if (alpha >= beta) {
            break;
        }
    }

    /* 6. Table store. Mate scores are stored ply-independently: the
     * internal score at this node is ±(ZUG_SEARCH_MATE - ply - k)
     * (k = mate distance from THIS node), and adding or subtracting
     * `ply` leaves ±(ZUG_SEARCH_MATE - k), a property of the
     * position alone. The probe re-adjusts the value to its own ply
     * (the inverse), so a stored mate reports the correct distance at any
     * probing node. The stored move on a mate store is the first move
     * of the mating line (a real move). Repetition results are never
     * stored (path-dependent; the repetition check above returns
     * before this point). |value| <= ZUG_SEARCH_MATE + MAX_DEPTH =
     * 100128, far inside int32_t. */
    if (table != NULL && depth > 0 && !repetition_sensitive) {
        ZugTTFlag flag = ZUG_TT_FLAG_EXACT;
        int32_t stored = tt_store_value(best, ply);

        if (best <= alpha_at_entry) {
            flag = ZUG_TT_FLAG_UPPER;
        } else if (best >= beta) {
            flag = ZUG_TT_FLAG_LOWER;
        }
        zug_tt_store(table, pos->hash, *best_move_out, stored, (int16_t)depth,
                     flag);
    }

    return best;
}

static void search_windowed_history_debug(
    const ZugPosition *pos, const ZugHistory *initial_history, int depth,
    int32_t alpha, int32_t beta, ZugTranspositionTable *table,
    ZugSearchResult *result, ZugSearchDebug *debug)
{
    ZugPosition working;
    ZugHistory history;
    SearchWorkspace workspace = {0};
    ZugMove best_move = ZUG_MOVE_NONE;
    uint64_t nodes = 0;
    bool repetition = false;

    assert(pos != NULL);
    assert(initial_history != NULL);
    assert(initial_history->count > 0);
    assert(initial_history->count <= ZUG_HISTORY_MAX);
    assert(initial_history->hashes[initial_history->count - 1] == pos->hash);
    assert(depth >= 0 && depth <= ZUG_SEARCH_MAX_DEPTH);
    assert(-ZUG_SEARCH_INF <= alpha && alpha < beta);
    assert(beta <= ZUG_SEARCH_INF);
    assert(result != NULL);

    if (debug != NULL) {
        *debug = (ZugSearchDebug){0};
    }

    working = *pos;
    history = *initial_history;
    result->score = search_node(
        &working, depth, alpha, beta, 0, &history, table, false, &workspace,
        &nodes, debug, NULL, &repetition, &best_move);
    result->best_move = best_move;
    result->nodes = nodes;
}

void zug_search_windowed_debug(const ZugPosition *pos, int depth, int32_t alpha,
                               int32_t beta, ZugTranspositionTable *table,
                               ZugSearchResult *result, ZugSearchDebug *debug)
{
    ZugHistory history;

    assert(pos != NULL);
    zug_history_init(&history, pos->hash);
    search_windowed_history_debug(pos, &history, depth, alpha, beta, table,
                                  result, debug);
}

void zug_search_windowed_history_debug(const ZugPosition *pos,
                                       const ZugHistory *initial_history,
                                       int depth, int32_t alpha, int32_t beta,
                                       ZugTranspositionTable *table,
                                       ZugSearchResult *result,
                                       ZugSearchDebug *debug)
{
    search_windowed_history_debug(pos, initial_history, depth, alpha, beta,
                                  table, result, debug);
}

void zug_search_windowed_history_child_debug(
    const ZugPosition *parent, const ZugHistory *initial_history, ZugMove move,
    int depth, int32_t alpha, int32_t beta, ZugTranspositionTable *table,
    ZugSearchResult *result, ZugSearchDebug *debug)
{
    ZugPosition child;
    ZugHistory history;
    ZugUndo undo;
    ZugMove child_best = ZUG_MOVE_NONE;
    SearchWorkspace workspace = {0};
    uint64_t nodes = 0;
    bool repetition = false;

    assert(parent != NULL);
    assert(initial_history != NULL);
    assert(result != NULL);
    assert(initial_history->count > 0);
    assert(initial_history->count <= ZUG_HISTORY_MAX);
    assert(initial_history->hashes[initial_history->count - 1] == parent->hash);
    assert(zug_move_is_legal(parent, move));
    assert(depth >= 1 && depth <= ZUG_SEARCH_MAX_DEPTH);
    assert(-ZUG_SEARCH_INF <= alpha && alpha < beta);
    assert(beta <= ZUG_SEARCH_INF);

    if (debug != NULL) {
        *debug = (ZugSearchDebug){0};
    }
    child = *parent;
    history = *initial_history;
    zug_position_make(&child, move, &undo);
    assert(zug_history_push(&history, child.hash));
    result->score =
        -search_node(&child, depth - 1, -beta, -alpha, 1, &history, table,
                     false, &workspace, &nodes, debug, NULL, &repetition,
                     &child_best);
    result->best_move = child_best;
    result->nodes = nodes;
}

void zug_search_windowed_controlled(const ZugPosition *pos, int depth,
                                    int32_t alpha, int32_t beta,
                                    ZugTranspositionTable *table,
                                    ZugSearchRun *run, ZugSearchResult *result)
{
    ZugPosition working;
    ZugHistory history;
    SearchWorkspace workspace = {0};
    ZugMove best_move = ZUG_MOVE_NONE;
    uint64_t nodes = 0;
    bool repetition = false;

    assert(pos != NULL);
    assert(result != NULL);
    assert(depth >= 0 && depth <= ZUG_SEARCH_MAX_DEPTH);
    assert(run != NULL);
    working = *pos;
    zug_history_init(&history, working.hash);
    result->score = search_node(
        &working, depth, alpha, beta, 0, &history, table, false, &workspace,
        &nodes, NULL, run, &repetition, &best_move);
    result->best_move = best_move;
    result->nodes = nodes;
}

void zug_search_windowed(const ZugPosition *pos, int depth, int32_t alpha,
                         int32_t beta, ZugTranspositionTable *table,
                         ZugSearchResult *result)
{
    zug_search_windowed_debug(pos, depth, alpha, beta, table, result, NULL);
}

void zug_search_extract_pv(const ZugPosition *pos,
                           const ZugTranspositionTable *table,
                           size_t max_length, ZugMove *pv, size_t *pv_length)
{
    ZugPosition working;
    ZugHistory history;
    size_t remaining;

    assert(pos != NULL);
    assert(pv != NULL);
    assert(pv_length != NULL);
    assert(max_length <= ZUG_SEARCH_PV_MAX_LENGTH);

    *pv_length = 0;
    if (table == NULL || max_length == 0) {
        return;
    }

    ZugTTEntry entry;
    if (!zug_tt_probe(table, pos->hash, &entry) || entry.depth <= 0) {
        return;
    }

    remaining =
        max_length < (size_t)entry.depth ? max_length : (size_t)entry.depth;
    working = *pos;
    zug_history_init(&history, working.hash);

    while (remaining > 0) {
        ZugMove legal[ZUG_MOVE_LIST_MAX];
        size_t legal_count =
            zug_move_gen_legal(&working, legal, ZUG_MOVE_LIST_MAX);
        bool stored_move_is_legal = false;

        if (legal_count == 0 || !zug_tt_probe(table, working.hash, &entry) ||
            entry.depth <= 0 || (size_t)entry.depth < remaining ||
            zug_move_is_none(entry.move)) {
            return;
        }

        for (size_t i = 0; i < legal_count; ++i) {
            if (legal[i] == entry.move) {
                stored_move_is_legal = true;
                break;
            }
        }
        if (!stored_move_is_legal) {
            return;
        }

        ZugPosition next = working;
        ZugUndo undo;
        zug_position_make(&next, entry.move, &undo);
        if (zug_history_occurrences(&history, next.hash) > 0) {
            return;
        }
        if (!zug_history_push(&history, next.hash)) {
            return;
        }

        pv[*pv_length] = entry.move;
        ++*pv_length;
        working = next;
        --remaining;
    }
}

void zug_search(const ZugPosition *pos, const ZugSearchOptions *options,
                ZugSearchResult *result)
{
    assert(pos != NULL);
    assert(options != NULL);
    assert(result != NULL);
    assert(options->depth >= 0 && options->depth <= ZUG_SEARCH_MAX_DEPTH);

    zug_search_windowed(pos, options->depth, -ZUG_SEARCH_INF, ZUG_SEARCH_INF,
                        options->table, result);
}
