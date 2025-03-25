#ifndef ZUG_BITBOARD_H
#define ZUG_BITBOARD_H

/*
 * Bitboard helpers over the little-endian rank-file square mapping
 * (see zug/types.h): bit N of a bitboard corresponds to
 * square N, with a1 = bit 0 and h8 = bit 63.
 *
 * All helpers require squares in 0..63; they never shift by the type
 * width and never shift signed values.
 */

#include <stdbool.h>
#include <stdint.h>

#include "zug/types.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef uint64_t ZugBitboard;

/* Single bit for a square (1ULL << square). */
ZugBitboard zug_bb_square(ZugSquare square);

/* True if the square's bit is set. */
bool zug_bb_test(ZugBitboard bb, ZugSquare square);

/* Return bb with the square's bit set. */
ZugBitboard zug_bb_set(ZugBitboard bb, ZugSquare square);

/* Return bb with the square's bit cleared. */
ZugBitboard zug_bb_clear(ZugBitboard bb, ZugSquare square);

/* Number of set bits (0..64). */
int zug_bb_popcount(ZugBitboard bb);

/* Index of the least significant set bit, or ZUG_SQUARE_NONE if bb is
 * empty. */
ZugSquare zug_bb_lsb(ZugBitboard bb);

/* Remove and return the least significant set bit of *bb. Returns
 * ZUG_SQUARE_NONE and leaves *bb unchanged if *bb is empty. Safe
 * iteration idiom:
 *
 *     while (bb != 0) {
 *         ZugSquare sq = zug_bb_pop_lsb(&bb);
 *         ...
 *     }
 */
ZugSquare zug_bb_pop_lsb(ZugBitboard *bb);

/* All eight squares of a file (a = 0x0101...01, ..., h = 0x8080...80). */
ZugBitboard zug_bb_file_mask(ZugFile file);

/* All eight squares of a rank (rank 1 = 0xff, ..., rank 8 = 0xff << 56). */
ZugBitboard zug_bb_rank_mask(ZugRank rank);

#ifdef __cplusplus
}
#endif

#endif
