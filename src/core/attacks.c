#include "zug/attacks.h"

#include <assert.h>
#include <stdbool.h>
#include <stddef.h>

/* File/rank stepping delta. Applied to the origin's file and rank with
 * bounds checks, so no offset ever produces an invalid square. */
typedef struct ZugOffset {
    int file;
    int rank;
} ZugOffset;

static bool square_on_board(int file, int rank)
{
    return file >= 0 && file < ZUG_FILE_COUNT && rank >= 0 &&
           rank < ZUG_RANK_COUNT;
}

/* Attacks of a piece described by offsets: each offset that lands on
 * the board contributes one square. Ignores occupancy. */
static ZugBitboard offset_attacks(ZugSquare square, const ZugOffset *offsets,
                                  size_t count)
{
    int file = (int)zug_square_file(square);
    int rank = (int)zug_square_rank(square);
    ZugBitboard attacks = 0;

    for (size_t i = 0; i < count; ++i) {
        int target_file = file + offsets[i].file;
        int target_rank = rank + offsets[i].rank;

        if (square_on_board(target_file, target_rank)) {
            attacks =
                zug_bb_set(attacks, zug_square_make((ZugFile)target_file,
                                                    (ZugRank)target_rank));
        }
    }
    return attacks;
}

/* Attacks of a slider: walk each direction one square at a time until
 * the board edge; the first occupied square is included and stops the
 * ray. */
static ZugBitboard ray_attacks(ZugSquare square, ZugBitboard occupied,
                               const ZugOffset *directions, size_t count)
{
    int file = (int)zug_square_file(square);
    int rank = (int)zug_square_rank(square);
    ZugBitboard attacks = 0;

    for (size_t i = 0; i < count; ++i) {
        int target_file = file + directions[i].file;
        int target_rank = rank + directions[i].rank;

        while (square_on_board(target_file, target_rank)) {
            ZugSquare target =
                zug_square_make((ZugFile)target_file, (ZugRank)target_rank);

            attacks = zug_bb_set(attacks, target);
            if (zug_bb_test(occupied, target)) {
                break;
            }
            target_file += directions[i].file;
            target_rank += directions[i].rank;
        }
    }
    return attacks;
}

ZugBitboard zug_attacks_knight(ZugSquare square)
{
    static const ZugOffset offsets[8] = {
        {1, 2}, {2, 1}, {2, -1}, {1, -2}, {-1, -2}, {-2, -1}, {-2, 1}, {-1, 2},
    };

    assert(square >= ZUG_SQUARE_A1 && square < ZUG_SQUARE_COUNT);
    return offset_attacks(square, offsets, 8);
}

ZugBitboard zug_attacks_king(ZugSquare square)
{
    static const ZugOffset offsets[8] = {
        {1, 0}, {1, 1}, {0, 1}, {-1, 1}, {-1, 0}, {-1, -1}, {0, -1}, {1, -1},
    };

    assert(square >= ZUG_SQUARE_A1 && square < ZUG_SQUARE_COUNT);
    return offset_attacks(square, offsets, 8);
}

ZugBitboard zug_attacks_pawn(ZugColor color, ZugSquare square)
{
    static const ZugOffset white_offsets[2] = {{-1, 1}, {1, 1}};
    static const ZugOffset black_offsets[2] = {{-1, -1}, {1, -1}};

    assert(color == ZUG_WHITE || color == ZUG_BLACK);
    assert(square >= ZUG_SQUARE_A1 && square < ZUG_SQUARE_COUNT);
    if (color == ZUG_WHITE) {
        return offset_attacks(square, white_offsets, 2);
    }
    return offset_attacks(square, black_offsets, 2);
}

ZugBitboard zug_attacks_bishop(ZugSquare square, ZugBitboard occupied)
{
    static const ZugOffset directions[4] = {
        {1, 1},
        {1, -1},
        {-1, 1},
        {-1, -1},
    };

    assert(square >= ZUG_SQUARE_A1 && square < ZUG_SQUARE_COUNT);
    return ray_attacks(square, occupied, directions, 4);
}

ZugBitboard zug_attacks_rook(ZugSquare square, ZugBitboard occupied)
{
    static const ZugOffset directions[4] = {
        {1, 0},
        {-1, 0},
        {0, 1},
        {0, -1},
    };

    assert(square >= ZUG_SQUARE_A1 && square < ZUG_SQUARE_COUNT);
    return ray_attacks(square, occupied, directions, 4);
}

ZugBitboard zug_attacks_queen(ZugSquare square, ZugBitboard occupied)
{
    assert(square >= ZUG_SQUARE_A1 && square < ZUG_SQUARE_COUNT);
    return zug_attacks_bishop(square, occupied) |
           zug_attacks_rook(square, occupied);
}

ZugBitboard zug_attacks_piece(ZugPiece piece, ZugSquare square,
                              ZugBitboard occupied)
{
    assert(piece >= ZUG_WHITE_PAWN && piece < ZUG_PIECE_COUNT);
    assert(square >= ZUG_SQUARE_A1 && square < ZUG_SQUARE_COUNT);

    switch (zug_piece_type(piece)) {
    case ZUG_PAWN:
        return zug_attacks_pawn(zug_piece_color(piece), square);
    case ZUG_KNIGHT:
        return zug_attacks_knight(square);
    case ZUG_BISHOP:
        return zug_attacks_bishop(square, occupied);
    case ZUG_ROOK:
        return zug_attacks_rook(square, occupied);
    case ZUG_QUEEN:
        return zug_attacks_queen(square, occupied);
    case ZUG_KING:
        return zug_attacks_king(square);
    case ZUG_PIECE_TYPE_COUNT:
    case ZUG_PIECE_TYPE_NONE:
        break;
    }
    assert(false); /* unreachable: piece was asserted valid */
    return 0;
}
