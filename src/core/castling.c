#include "castling.h"

#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "zug/position.h"
#include "zug/types.h"

/* Castling feasibility, shared by zug_move_parse and zug_move_gen
 * (see castling.h): the king on its home square, the matching right
 * still set, the mover's rook on the corner, and every square strictly
 * between king and rook empty (kingside: f- and g-file squares;
 * queenside: b-, c-, and d-file squares). */
bool zug_castling_available(const ZugPosition *pos, ZugColor mover,
                            ZugSquare from, ZugSquare to)
{
    ZugSquare king_home;
    ZugSquare corner;
    ZugRank home_rank;
    ZugSquare mid1;
    ZugSquare mid2;
    ZugSquare mid3;
    uint8_t right;

    assert(pos != NULL);

    king_home = (mover == ZUG_WHITE) ? ZUG_SQUARE_E1 : ZUG_SQUARE_E8;
    if (from != king_home) {
        return false;
    }
    home_rank = zug_square_rank(king_home);

    if (zug_square_file(to) == ZUG_FILE_G) {
        corner = (mover == ZUG_WHITE) ? ZUG_SQUARE_H1 : ZUG_SQUARE_H8;
        mid1 = zug_square_make(ZUG_FILE_F, home_rank);
        mid2 = zug_square_make(ZUG_FILE_G, home_rank);
        mid3 = ZUG_SQUARE_NONE;
        right = (mover == ZUG_WHITE) ? (uint8_t)ZUG_CASTLING_WHITE_KINGSIDE
                                     : (uint8_t)ZUG_CASTLING_BLACK_KINGSIDE;
    } else if (zug_square_file(to) == ZUG_FILE_C) {
        corner = (mover == ZUG_WHITE) ? ZUG_SQUARE_A1 : ZUG_SQUARE_A8;
        mid1 = zug_square_make(ZUG_FILE_B, home_rank);
        mid2 = zug_square_make(ZUG_FILE_C, home_rank);
        mid3 = zug_square_make(ZUG_FILE_D, home_rank);
        right = (mover == ZUG_WHITE) ? (uint8_t)ZUG_CASTLING_WHITE_QUEENSIDE
                                     : (uint8_t)ZUG_CASTLING_BLACK_QUEENSIDE;
    } else {
        return false;
    }

    if ((pos->castling_rights & right) == 0) {
        return false;
    }
    if (pos->mailbox[corner] != zug_piece_make(mover, ZUG_ROOK)) {
        return false;
    }
    if (pos->mailbox[mid1] != ZUG_PIECE_NONE ||
        pos->mailbox[mid2] != ZUG_PIECE_NONE ||
        (mid3 != ZUG_SQUARE_NONE && pos->mailbox[mid3] != ZUG_PIECE_NONE)) {
        return false;
    }
    return true;
}
