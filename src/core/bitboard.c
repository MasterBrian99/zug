#include "zug/bitboard.h"

#include <assert.h>
#include <stddef.h>

ZugBitboard zug_bb_square(ZugSquare square)
{
    assert(square >= ZUG_SQUARE_A1 && square < ZUG_SQUARE_COUNT);
    return 1ULL << square;
}

bool zug_bb_test(ZugBitboard bb, ZugSquare square)
{
    assert(square >= ZUG_SQUARE_A1 && square < ZUG_SQUARE_COUNT);
    return (bb & (1ULL << square)) != 0;
}

ZugBitboard zug_bb_set(ZugBitboard bb, ZugSquare square)
{
    assert(square >= ZUG_SQUARE_A1 && square < ZUG_SQUARE_COUNT);
    return bb | (1ULL << square);
}

ZugBitboard zug_bb_clear(ZugBitboard bb, ZugSquare square)
{
    assert(square >= ZUG_SQUARE_A1 && square < ZUG_SQUARE_COUNT);
    return bb & ~(1ULL << square);
}

int zug_bb_popcount(ZugBitboard bb)
{
    int count = 0;

    while (bb != 0) {
        bb &= bb - 1;
        ++count;
    }
    return count;
}

ZugSquare zug_bb_lsb(ZugBitboard bb)
{
    int square = 0;

    if (bb == 0) {
        return ZUG_SQUARE_NONE;
    }
    while ((bb & 1ULL) == 0) {
        bb >>= 1;
        ++square;
    }
    return (ZugSquare)square;
}

ZugSquare zug_bb_pop_lsb(ZugBitboard *bb)
{
    ZugSquare square;

    assert(bb != NULL);
    if (*bb == 0) {
        return ZUG_SQUARE_NONE;
    }
    square = zug_bb_lsb(*bb);
    *bb &= *bb - 1;
    return square;
}

ZugBitboard zug_bb_file_mask(ZugFile file)
{
    static const ZugBitboard masks[ZUG_FILE_COUNT] = {
        0x0101010101010101ULL, 0x0202020202020202ULL, 0x0404040404040404ULL,
        0x0808080808080808ULL, 0x1010101010101010ULL, 0x2020202020202020ULL,
        0x4040404040404040ULL, 0x8080808080808080ULL,
    };

    assert(file >= ZUG_FILE_A && file < ZUG_FILE_COUNT);
    return masks[file];
}

ZugBitboard zug_bb_rank_mask(ZugRank rank)
{
    static const ZugBitboard masks[ZUG_RANK_COUNT] = {
        0x00000000000000FFULL, 0x000000000000FF00ULL, 0x0000000000FF0000ULL,
        0x00000000FF000000ULL, 0x000000FF00000000ULL, 0x0000FF0000000000ULL,
        0x00FF000000000000ULL, 0xFF00000000000000ULL,
    };

    assert(rank >= ZUG_RANK_1 && rank < ZUG_RANK_COUNT);
    return masks[rank];
}
