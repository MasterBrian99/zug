#ifndef ZUG_PERFT_H
#define ZUG_PERFT_H

/*
 * Perft: count the leaf nodes of the legal move tree to a depth.
 *
 * Perft is the standard move-generation correctness oracle: for a
 * position, perft(depth) is the number of legal move sequences of
 * length `depth` from it, where the legality filter (zug_move_is_legal,
 * see zug/legal.h) is applied at every ply. The published perft
 * reference values for the standard positions are the trusted oracle
 * for the legality filter itself: a mismatch is a filter bug.
 *
 * No dynamic allocation: each recursion level uses a
 * ZugMove[ZUG_MOVE_LIST_MAX] stack buffer and makes/unmakes in place.
 * No global mutable state. Counts are uint64_t (startpos perft(11) is
 * ~2.1e15, well within range).
 */

#include <stddef.h>
#include <stdint.h>

#include "zug/move.h"
#include "zug/movegen.h"
#include "zug/position.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Count perft leaf nodes to `depth` from `pos`. depth == 0 returns 1
 * (the position itself is one leaf). For depth >= 1: generate the
 * pseudo-legal moves, apply the legality filter, make each legal move
 * (in place, with a ZugUndo), recurse to depth-1, and unmake. Returns
 * the total node count. depth must be >= 0 (asserted). pos must not be
 * NULL (asserted). The caller's position is unchanged. */
uint64_t zug_perft(const ZugPosition *pos, int depth);

/* Perft divide callback: receives the UCI name of a legal root move
 * (NUL-terminated, fixed buffer valid only for the duration of the
 * call) and its perft(depth-1) count. Return 0 to continue, non-zero
 * to stop the iteration. */
typedef int (*ZugPerftDivideCallback)(const char *uci_name, uint64_t count,
                                      void *user);

/* Perft divide: for each LEGAL root move of pos, call `callback` with
 * the move's UCI name and its perft(depth-1) count. The sum of the
 * per-move counts equals zug_perft(pos, depth). Used by zug-perft
 * --divide for debugging against published divide tables. depth must
 * be >= 1 (asserted); pos and callback must not be NULL (asserted).
 * The caller's position is unchanged. */
void zug_perft_divide(const ZugPosition *pos, int depth,
                      ZugPerftDivideCallback callback, void *user);

#ifdef __cplusplus
}
#endif

#endif
