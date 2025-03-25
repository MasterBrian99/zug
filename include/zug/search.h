#ifndef ZUG_SEARCH_H
#define ZUG_SEARCH_H

/*
 * Fixed-depth negamax search with alpha-beta pruning.
 *
 * Scores are integer centipawns from the perspective of the side to
 * move at the ROOT position (positive = good for the side to move).
 * This is the natural negamax perspective and matches the
 * transposition table's stored values (the Zobrist hash encodes side
 * to move, so a stored value is always from that position's
 * side-to-move perspective). To convert to White's perspective: leave
 * the score unchanged if the root side to move is White, negate it if
 * Black. zug_eval is White's perspective; the search converts it to
 * the side-to-move perspective at the leaves. A depth-0 leaf enters a
 * private capture-oriented quiescence search: non-checking nodes use
 * stand-pat plus legal captures, en-passant, and promotions; checked
 * nodes search all legal evasions. Qsearch results are not stored in the
 * full-depth transposition table.
 *
 * Mate scores: |score| >= ZUG_SEARCH_MATE_BOUND is a forced mate.
 * A side-to-move mate-in-1 scores ZUG_SEARCH_MATE - 1; being mated
 * scores -ZUG_SEARCH_MATE. Normal evaluation scores always have
 * |score| < ZUG_SEARCH_MATE_BOUND.
 *
 * The search is deterministic, integer-only, allocation-free, and free
 * of global mutable state: one bounded search workspace and ZugHistory per
 * call, plus caller-owned transposition table storage (NULL disables the
 * table). Moves are searched in a
 * deterministic order — the table's stored move first, then captures
 * by victim piece value descending (stable), then legal killer quiets,
 * then remaining quiets by private history score descending (stable on
 * generation-order ties) — and ties in score are broken by that order
 * (the FIRST move achieving the best score wins). The
 * caller's position is never modified: the search works on a private
 * copy (the perft pattern).
 *
 * The transposition table stores mate scores ply-independently: an
 * internal mate score ±(ZUG_SEARCH_MATE - ply - k) is stored as
 * ±(ZUG_SEARCH_MATE - k) (k = mate distance from the storing node)
 * and re-adjusted to the probing node's ply on probe, so a stored
 * mate reports the correct distance at any ply.
 */

#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "zug/move.h"
#include "zug/position.h"
#include "zug/transposition.h"

#ifdef __cplusplus
extern "C" {
#endif

enum {
    ZUG_SEARCH_MATE = 100000,
    ZUG_SEARCH_MATE_BOUND = ZUG_SEARCH_MATE / 2,
    /* Maximum supported depth. Per-ply move storage is in a bounded
     * caller-owned search workspace, not recursive stack frames. */
    ZUG_SEARCH_MAX_DEPTH = 128
};

typedef struct ZugSearchOptions {
    int depth;                    /* plies to search, 0..MAX_DEPTH */
    ZugTranspositionTable *table; /* caller-owned, or NULL to disable */
} ZugSearchOptions;

typedef struct ZugSearchResult {
    ZugMove best_move; /* ZUG_MOVE_NONE if the side to move has no
                        * legal move (checkmate or stalemate) or if
                        * depth == 0 */
    int32_t score;     /* centipawns, root side-to-move perspective */
    uint64_t nodes;    /* search nodes visited, including the root,
                        * leaves, terminal (mate/stalemate) nodes,
                        * repetition-draw nodes, table-cutoff nodes,
                        * and qsearch entries. Every full-width and qsearch
                        * entry is counted exactly once; static evaluation
                        * adds no node, while checked-frontier worker entries
                        * are counted when they participate in search.
                        * Deterministic: identical for a fixed
                        * position, depth, and fresh table on every
                        * run and on every compiler. */
} ZugSearchResult;

enum {
    ZUG_SEARCH_PV_MAX_LENGTH = ZUG_SEARCH_MAX_DEPTH
};

/* Walk a caller-owned transposition table from pos and write at most
 * max_length legal stored moves into pv. The caller's position and table are
 * unchanged. The walk uses a private position and repetition history, accepts
 * all non-empty TT flags, and stops on missing or insufficient entries, no
 * move, illegal moves, terminal positions, repetition, or the length bound.
 * pos, pv, and pv_length must not be NULL (asserted); table may be NULL and
 * max_length may be zero. */
void zug_search_extract_pv(const ZugPosition *pos,
                           const ZugTranspositionTable *table,
                           size_t max_length, ZugMove *pv, size_t *pv_length);

typedef void (*ZugSearchIterationCallback)(int depth, int32_t score,
                                           uint64_t nodes, void *context);

typedef struct ZugIterativeOptions {
    int max_depth;                /* 1..ZUG_SEARCH_MAX_DEPTH */
    int64_t time_budget_ms;       /* <= 0 means no budget */
    ZugTranspositionTable *table; /* caller-owned, or NULL */
    ZugSearchIterationCallback on_iteration;
    void *callback_context;
} ZugIterativeOptions;

typedef struct ZugIterativeResult {
    ZugMove best_move;
    int32_t score;
    uint64_t nodes;      /* cumulative nodes from every attempt, including
                          * failed aspiration retries and fallback */
    int depth_completed; /* at least 1 */
} ZugIterativeResult;

typedef struct ZugSearchControl {
    atomic_bool stop_requested;
    atomic_bool ponderhit;
    uint64_t node_limit;    /* 0 means unlimited */
    int64_t time_budget_ms; /* <= 0 means unlimited */
    bool infinite;
    bool ponder;
} ZugSearchControl;

typedef struct ZugControlledOptions {
    int max_depth;
    int64_t time_budget_ms;
    uint64_t node_limit;
    int mate_limit;
    ZugTranspositionTable *table;
    const ZugMove *searchmoves;
    size_t searchmove_count;
    ZugSearchControl *control;
    ZugSearchIterationCallback on_iteration;
    void *callback_context;
} ZugControlledOptions;

typedef struct ZugControlledResult {
    ZugMove best_move;
    int32_t score;
    uint64_t nodes;
    int depth_completed;
    bool completed;
    bool aborted;
} ZugControlledResult;

void zug_search_control_init(ZugSearchControl *control);
void zug_search_control_stop(ZugSearchControl *control);
void zug_search_control_ponderhit(ZugSearchControl *control);

/* Additive cancellable iterative search. Only completed iterations update
 * the result or invoke the callback. Existing iterative APIs remain
 * synchronous and unchanged. */
void zug_search_controlled(const ZugPosition *pos,
                           const ZugControlledOptions *options,
                           ZugControlledResult *result);

/* Search pos to options->depth with the full internal window. The caller's
 * position is unchanged (the search works on a private copy — the perft
 * pattern). pos, options, and result must not be NULL (asserted);
 * options->depth must be in 0..ZUG_SEARCH_MAX_DEPTH (asserted);
 * options->table may be NULL. On return *result holds the best move and
 * score. Aspiration windows are never used by this API. */
void zug_search(const ZugPosition *pos, const ZugSearchOptions *options,
                ZugSearchResult *result);

/* Run fixed-depth searches at depths 1..max_depth. Depth 1 uses the full
 * window. Later non-mate scores seed a 32-centipawn aspiration half-window;
 * failed attempts widen it to 64, 128, 256, and 512 centipawns before one
 * full-window fallback. At most four retries follow the initial attempt.
 * Failed attempts publish no callback and no partial result, but their nodes
 * are included in cumulative result and callback totals. With a positive
 * budget, the budget gates the start of each iteration and the running
 * iteration, including all retries, completes. */
void zug_search_iterative(const ZugPosition *pos,
                          const ZugIterativeOptions *options,
                          ZugIterativeResult *result);

#ifdef __cplusplus
}
#endif

#endif
