#include "zug/search.h"

#include <assert.h>

#include "zug/bitboard.h"
#include "zug/eval.h"
#include "zug/legal.h"
#include "zug/movegen.h"
#include "zug/repetition.h"
#include "zug/types.h"

/* Window bound: strictly beyond every possible returned score
 * (ZUG_SEARCH_MATE + margin) so that (a) negating any score that can
 * flow through the search never overflows int32_t and (b) the full
 * window at the root never fails high or low. */
enum {
    ZUG_SEARCH_INF = ZUG_SEARCH_MATE + 1000
};

/* Negamax worker over the subtree below `pos` (a mutable working
 * copy). `pos->hash` is always the most recent entry of `history`
 * (the root's was placed by zug_history_init; every recursion pushes
 * the child's hash before descending and pops it after). Returns the
 * score from the perspective of pos->side_to_move and fills
 * *best_move_out with the best move found (ZUG_MOVE_NONE when the
 * node is a terminal leaf, a repetition draw, or a table cutoff).
 *
 * Order of operations matters: repetition is checked first (it is
 * path-dependent, so the table cannot represent it and repetition
 * results are never stored); the table probe comes next; move
 * generation (which also detects checkmate/stalemate) precedes the
 * depth-0 leaf, so a mated side at depth 0 is scored as mated, never
 * by the static evaluation. Legal moves are generated at every node
 * including leaves: this is correct-by-construction, not fast.
 *
 * Recursion is deliberate and bounded by options->depth, asserted
 * <= ZUG_SEARCH_MAX_DEPTH; each level carries one
 * ZugMove[ZUG_MOVE_LIST_MAX] buffer (the perft pattern). */
// NOLINTNEXTLINE(misc-no-recursion)
static int32_t search_node(ZugPosition *pos, int depth, int32_t alpha,
                           int32_t beta, int ply, ZugHistory *history,
                           ZugTranspositionTable *table, ZugMove *best_move_out)
{
    ZugMove moves[ZUG_MOVE_LIST_MAX];
    size_t count;
    int32_t best;
    int32_t alpha_at_entry;

    *best_move_out = ZUG_MOVE_NONE;

    /* 1. Repetition: a draw is path-dependent, so it is checked
     * before the table and its result is never stored. */
    if (zug_is_repetition(history, pos->hash, 3)) {
        return 0;
    }

    /* 2. Table probe: the stored value is ply-independent (mate
     * scores are never stored), so a hit of sufficient depth can be
     * returned directly under its bound. */
    if (table != NULL) {
        ZugTTEntry entry;

        if (zug_tt_probe(table, pos->hash, &entry) && entry.depth >= depth) {
            if (entry.flag == ZUG_TT_FLAG_EXACT) {
                *best_move_out = entry.move;
                return entry.value;
            }
            if (entry.flag == ZUG_TT_FLAG_LOWER && entry.value >= beta) {
                *best_move_out = entry.move;
                return entry.value;
            }
            if (entry.flag == ZUG_TT_FLAG_UPPER && entry.value <= alpha) {
                *best_move_out = entry.move;
                return entry.value;
            }
        }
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

    /* 4. Leaf: the static evaluation, converted to the perspective of
     * the side to move. */
    if (depth <= 0) {
        int32_t eval = zug_eval(pos);

        return (pos->side_to_move == ZUG_WHITE) ? eval : -eval;
    }

    /* 5. Recursion over the legal moves in generation order. The
     * strict > comparison keeps the FIRST move achieving the best
     * score, making the result deterministic and pinnable. */
    alpha_at_entry = alpha;
    best = -ZUG_SEARCH_INF;
    for (size_t i = 0; i < count; ++i) {
        ZugUndo undo;
        ZugMove child_best = ZUG_MOVE_NONE;
        int32_t score;
        bool pushed;

        zug_position_make(pos, moves[i], &undo);
        pushed = zug_history_push(history, pos->hash);
        score = -search_node(pos, depth - 1, -beta, -alpha, ply + 1, history,
                             table, &child_best);
        if (pushed) {
            zug_history_pop(history);
        }
        zug_position_unmake(pos, moves[i], &undo);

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

    /* 6. Table store. Mate scores are deliberately NOT stored: they
     * are ply-dependent (ZUG_SEARCH_MATE - ply), and reusing one at a
     * different ply would report a wrong mate distance. A later phase
     * may store mate distances properly. */
    if (table != NULL && best > -ZUG_SEARCH_MATE_BOUND &&
        best < ZUG_SEARCH_MATE_BOUND) {
        ZugTTFlag flag = ZUG_TT_FLAG_EXACT;

        if (best <= alpha_at_entry) {
            flag = ZUG_TT_FLAG_UPPER;
        } else if (best >= beta) {
            flag = ZUG_TT_FLAG_LOWER;
        }
        zug_tt_store(table, pos->hash, *best_move_out, best, (int16_t)depth,
                     flag);
    }

    return best;
}

void zug_search(const ZugPosition *pos, const ZugSearchOptions *options,
                ZugSearchResult *result)
{
    ZugPosition working;
    ZugHistory history;
    ZugMove best_move = ZUG_MOVE_NONE;

    assert(pos != NULL);
    assert(options != NULL);
    assert(result != NULL);
    assert(options->depth >= 0 && options->depth <= ZUG_SEARCH_MAX_DEPTH);

    working = *pos;
    zug_history_init(&history, working.hash);

    result->score =
        search_node(&working, options->depth, -ZUG_SEARCH_INF, ZUG_SEARCH_INF,
                    0, &history, options->table, &best_move);
    result->best_move = best_move;
}
