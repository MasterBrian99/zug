#ifndef ZUG_MOVEGEN_H
#define ZUG_MOVEGEN_H

/*
 * Pseudo-legal move generation.
 *
 * zug_move_gen enumerates the pseudo-legal moves of the side to move:
 * every move zug_move_parse would accept on the same position (piece
 * geometry, promotion rules, castling rights/rook/path, en passant),
 * with no king-safety filter. A move that leaves the mover's king in
 * check, or castles through/into check, is still generated; the
 * legality filter (zug/legal.h) removes them.
 *
 * Generation order is deterministic: by piece type ascending (pawn,
 * knight, bishop, rook, queen, king), then by from square ascending,
 * then by to square ascending within a from square, with the four
 * promotion moves (n, b, r, q) emitted in that order for each promotion
 * target. No move equals ZUG_MOVE_NONE.
 *
 * No dynamic allocation and no global mutable state: generation is a
 * pure function of the position and the caller-supplied output buffer.
 */

#include <stddef.h>

#include "zug/move.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Always larger than the maximum number of moves in any chess
 * position (218), so a buffer of this size can never be truncated. */
enum {
    ZUG_MOVE_LIST_MAX = 256
};

/* Generate all pseudo-legal moves for pos->side_to_move into
 * moves[0..max). Returns the number of moves written (0 <= n <= max).
 * Writes at most `max` moves; for a real position with max >=
 * ZUG_MOVE_LIST_MAX the return is the full count and nothing is
 * truncated. pos and moves must not be NULL (asserted). max may be 0
 * (returns 0, writes nothing). */
size_t zug_move_gen(const ZugPosition *pos, ZugMove *moves, size_t max);

#ifdef __cplusplus
}
#endif

#endif
