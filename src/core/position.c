#include "zug/position.h"

#include <assert.h>
#include <string.h>

#include "zug/bitboard.h"
#include "zug/hash.h"
#include "zug/types.h"

static void place_piece(ZugPosition *pos, ZugSquare square, ZugPiece piece)
{
    ZugBitboard bit = zug_bb_square(square);

    pos->mailbox[square] = piece;
    pos->pieces[zug_piece_type(piece)] |= bit;
    pos->colors[zug_piece_color(piece)] |= bit;
    pos->occupancy |= bit;
}

void zug_position_startpos(ZugPosition *pos)
{
    static const ZugPieceType back_rank[ZUG_FILE_COUNT] = {
        ZUG_ROOK, ZUG_KNIGHT, ZUG_BISHOP, ZUG_QUEEN,
        ZUG_KING, ZUG_BISHOP, ZUG_KNIGHT, ZUG_ROOK,
    };

    assert(pos != NULL);

    memset(pos, 0, sizeof(*pos));
    for (int square = 0; square < ZUG_SQUARE_COUNT; ++square) {
        pos->mailbox[square] = ZUG_PIECE_NONE;
    }

    for (int file = 0; file < ZUG_FILE_COUNT; ++file) {
        ZugSquare white_back = zug_square_make((ZugFile)file, ZUG_RANK_1);
        ZugSquare white_pawn = zug_square_make((ZugFile)file, ZUG_RANK_2);
        ZugSquare black_pawn = zug_square_make((ZugFile)file, ZUG_RANK_7);
        ZugSquare black_back = zug_square_make((ZugFile)file, ZUG_RANK_8);

        place_piece(pos, white_back,
                    zug_piece_make(ZUG_WHITE, back_rank[file]));
        place_piece(pos, white_pawn, zug_piece_make(ZUG_WHITE, ZUG_PAWN));
        place_piece(pos, black_pawn, zug_piece_make(ZUG_BLACK, ZUG_PAWN));
        place_piece(pos, black_back,
                    zug_piece_make(ZUG_BLACK, back_rank[file]));
    }

    pos->side_to_move = ZUG_WHITE;
    pos->castling_rights = (uint8_t)ZUG_CASTLING_ALL;
    pos->en_passant_square = ZUG_SQUARE_NONE;
    pos->halfmove_clock = 0;
    pos->fullmove_number = 1;
    pos->hash = zug_position_hash(pos);
}

bool zug_position_is_valid(const ZugPosition *pos)
{
    ZugBitboard seen_type[ZUG_PIECE_TYPE_COUNT] = {0};
    ZugBitboard seen_color[ZUG_COLOR_COUNT] = {0};

    if (pos == NULL) {
        return false;
    }
    if (pos->side_to_move != ZUG_WHITE && pos->side_to_move != ZUG_BLACK) {
        return false;
    }
    if (pos->halfmove_clock < 0 || pos->fullmove_number < 1) {
        return false;
    }
    if ((pos->castling_rights & 0xF0u) != 0) {
        return false;
    }
    if (pos->en_passant_square != ZUG_SQUARE_NONE) {
        if (!zug_square_is_valid(pos->en_passant_square)) {
            return false;
        }
        ZugRank rank = zug_square_rank(pos->en_passant_square);
        if (rank != ZUG_RANK_3 && rank != ZUG_RANK_6) {
            return false;
        }
    }
    if ((pos->pieces[ZUG_PAWN] &
         (zug_bb_rank_mask(ZUG_RANK_1) | zug_bb_rank_mask(ZUG_RANK_8))) != 0) {
        return false;
    }
    if ((pos->colors[ZUG_WHITE] & pos->colors[ZUG_BLACK]) != 0) {
        return false;
    }
    if (pos->occupancy != (pos->colors[ZUG_WHITE] | pos->colors[ZUG_BLACK])) {
        return false;
    }

    for (int square = 0; square < ZUG_SQUARE_COUNT; ++square) {
        ZugPiece piece = pos->mailbox[square];
        ZugBitboard bit;

        if (piece == ZUG_PIECE_NONE) {
            continue;
        }
        if (piece < ZUG_WHITE_PAWN || piece >= ZUG_PIECE_COUNT) {
            return false;
        }
        bit = zug_bb_square((ZugSquare)square);
        if ((pos->pieces[zug_piece_type(piece)] & bit) == 0) {
            return false;
        }
        if ((pos->colors[zug_piece_color(piece)] & bit) == 0) {
            return false;
        }
        seen_type[zug_piece_type(piece)] |= bit;
        seen_color[zug_piece_color(piece)] |= bit;
    }

    for (int type = 0; type < ZUG_PIECE_TYPE_COUNT; ++type) {
        if (seen_type[type] != pos->pieces[type]) {
            return false;
        }
    }
    for (int color = 0; color < ZUG_COLOR_COUNT; ++color) {
        if (seen_color[color] != pos->colors[color]) {
            return false;
        }
    }

    if (zug_bb_popcount(pos->pieces[ZUG_KING] & pos->colors[ZUG_WHITE]) != 1) {
        return false;
    }
    if (zug_bb_popcount(pos->pieces[ZUG_KING] & pos->colors[ZUG_BLACK]) != 1) {
        return false;
    }
    return true;
}
