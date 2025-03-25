#ifndef ZUG_ATTACKS_H
#define ZUG_ATTACKS_H

/*
 * Attack generation: the set of squares attacked by a piece standing on
 * a given square.
 *
 * Design: every function here is a pure function of its
 * arguments. There is no global mutable state, no runtime-initialized
 * table, and therefore no initialization function; the functions are
 * safe to call at any time and in any order. Leapers (knight, king,
 * pawn) iterate over file-local static const offset arrays with bounds
 * checks; sliders (bishop, rook, queen) ray-walk with integer
 * file/rank stepping. Table-driven and magic-bitboard optimizations are
 * left for when the engine's speed demands them.
 *
 * Semantics:
 *   - Squares must be valid (0..63); color must be ZUG_WHITE or
 *     ZUG_BLACK; piece must be a valid colored piece. Violations are
 *     internal invariant errors and are asserted.
 *   - Attack sets never contain the origin square.
 *   - Leaper attacks are clipped at the board edge and ignore
 *     occupancy.
 *   - Pawn attacks are the two diagonal capture squares in the pawn's
 *     direction (white: rank + 1, black: rank - 1), clipped at the
 *     board edge. The functions are geometric and total: a pawn on the
 *     a- or h-file attacks one square; a (position-illegal) pawn on
 *     rank 1 or 8 may attack zero squares. Pushes are not included.
 *   - Slider attacks walk each ray until the board edge. The first
 *     occupied square on a ray (the blocker, of either color) is
 *     included in the result and stops the ray. With an empty occupied
 *     bitboard, sliders attack to the board edge.
 *   - Queen attacks equal bishop attacks OR rook attacks for the same
 *     square and occupancy.
 */

#include "zug/bitboard.h"
#include "zug/types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Occupancy-independent attacks. */
ZugBitboard zug_attacks_knight(ZugSquare square);
ZugBitboard zug_attacks_king(ZugSquare square);

/* Pawn capture attacks (the two diagonals in the pawn's direction).
 * Not occupancy-dependent; pushes are not included. */
ZugBitboard zug_attacks_pawn(ZugColor color, ZugSquare square);

/* Occupancy-aware slider attacks. */
ZugBitboard zug_attacks_bishop(ZugSquare square, ZugBitboard occupied);
ZugBitboard zug_attacks_rook(ZugSquare square, ZugBitboard occupied);
ZugBitboard zug_attacks_queen(ZugSquare square, ZugBitboard occupied);

/* Dispatcher: attacks of a colored piece on square. The piece's color
 * matters only for pawns. */
ZugBitboard zug_attacks_piece(ZugPiece piece, ZugSquare square,
                              ZugBitboard occupied);

#ifdef __cplusplus
}
#endif

#endif
