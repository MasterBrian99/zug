#include "zug/legal.h"

#include <assert.h>

#include "zug/attacks.h"
#include "zug/bitboard.h"
#include "zug/move.h"
#include "zug/movegen.h"
#include "zug/position.h"
#include "zug/types.h"

bool zug_position_square_attacked(const ZugPosition *pos, ZugSquare square,
                                  ZugColor by_color)
{
    ZugBitboard attackers;

    assert(pos != NULL);

    attackers = pos->colors[by_color];
    while (attackers != 0) {
        ZugSquare from = zug_bb_pop_lsb(&attackers);
        ZugPiece piece = pos->mailbox[from];

        if (zug_bb_test(zug_attacks_piece(piece, from, pos->occupancy),
                        square)) {
            return true;
        }
    }
    return false;
}

/* Castling legality: the king's start, pass-over, and destination
 * squares must all be unattacked by the enemy in the PRE-move position
 * (kingside: e1/f1/g1 white, e8/f8/g8 black; queenside: e1/d1/c1
 * white, e8/d8/c8 black). The rook's path is not checked; only the
 * king's. The pseudo-legal generator has already guaranteed the right
 * is set, the rook is on the corner, and the path squares are empty. */
static bool castling_rights_match_board(const ZugPosition *pos)
{
    if ((pos->castling_rights & ZUG_CASTLING_WHITE_KINGSIDE) != 0 &&
        (pos->mailbox[ZUG_SQUARE_E1] != ZUG_WHITE_KING ||
         pos->mailbox[ZUG_SQUARE_H1] != ZUG_WHITE_ROOK)) {
        return false;
    }
    if ((pos->castling_rights & ZUG_CASTLING_WHITE_QUEENSIDE) != 0 &&
        (pos->mailbox[ZUG_SQUARE_E1] != ZUG_WHITE_KING ||
         pos->mailbox[ZUG_SQUARE_A1] != ZUG_WHITE_ROOK)) {
        return false;
    }
    if ((pos->castling_rights & ZUG_CASTLING_BLACK_KINGSIDE) != 0 &&
        (pos->mailbox[ZUG_SQUARE_E8] != ZUG_BLACK_KING ||
         pos->mailbox[ZUG_SQUARE_H8] != ZUG_BLACK_ROOK)) {
        return false;
    }
    if ((pos->castling_rights & ZUG_CASTLING_BLACK_QUEENSIDE) != 0 &&
        (pos->mailbox[ZUG_SQUARE_E8] != ZUG_BLACK_KING ||
         pos->mailbox[ZUG_SQUARE_A8] != ZUG_BLACK_ROOK)) {
        return false;
    }
    return true;
}

static bool en_passant_is_consistent(const ZugPosition *pos)
{
    ZugSquare target = pos->en_passant_square;
    ZugSquare captured_square;
    ZugPiece captured_piece;
    ZugMove moves[ZUG_MOVE_LIST_MAX];
    size_t move_count;

    if (target == ZUG_SQUARE_NONE) {
        return true;
    }
    if (pos->side_to_move == ZUG_WHITE) {
        if (zug_square_rank(target) != ZUG_RANK_6) {
            return false;
        }
        captured_square = (ZugSquare)((int)target - (int)ZUG_FILE_COUNT);
        captured_piece = ZUG_BLACK_PAWN;
    } else {
        if (zug_square_rank(target) != ZUG_RANK_3) {
            return false;
        }
        captured_square = (ZugSquare)((int)target + (int)ZUG_FILE_COUNT);
        captured_piece = ZUG_WHITE_PAWN;
    }
    if (pos->mailbox[target] != ZUG_PIECE_NONE ||
        pos->mailbox[captured_square] != captured_piece) {
        return false;
    }

    move_count = zug_move_gen(pos, moves, ZUG_MOVE_LIST_MAX);
    for (size_t i = 0; i < move_count; ++i) {
        if (zug_move_kind(moves[i]) == ZUG_MOVE_KIND_EN_PASSANT &&
            zug_move_to(moves[i]) == target &&
            zug_move_is_legal(pos, moves[i])) {
            return true;
        }
    }
    return false;
}

bool zug_position_is_legal(const ZugPosition *pos)
{
    ZugSquare white_king;
    ZugSquare black_king;
    bool white_in_check;
    bool black_in_check;

    if (!zug_position_is_valid(pos)) {
        return false;
    }
    if (!castling_rights_match_board(pos) || !en_passant_is_consistent(pos)) {
        return false;
    }

    white_king = zug_bb_lsb(pos->colors[ZUG_WHITE] & pos->pieces[ZUG_KING]);
    black_king = zug_bb_lsb(pos->colors[ZUG_BLACK] & pos->pieces[ZUG_KING]);
    if (zug_position_square_attacked(pos, white_king, ZUG_BLACK) &&
        zug_position_square_attacked(pos, black_king, ZUG_WHITE)) {
        return false;
    }
    if (zug_bb_test(zug_attacks_king(white_king), black_king)) {
        return false;
    }

    white_in_check = zug_position_square_attacked(pos, white_king, ZUG_BLACK);
    black_in_check = zug_position_square_attacked(pos, black_king, ZUG_WHITE);
    if ((pos->side_to_move == ZUG_WHITE && black_in_check) ||
        (pos->side_to_move == ZUG_BLACK && white_in_check)) {
        return false;
    }
    return true;
}

static bool castling_path_safe(const ZugPosition *pos, ZugColor mover,
                               ZugSquare king_to)
{
    ZugSquare home = (mover == ZUG_WHITE) ? ZUG_SQUARE_E1 : ZUG_SQUARE_E8;
    ZugSquare through;
    ZugColor foe = (ZugColor)(mover ^ 1);

    if (zug_square_file(king_to) == ZUG_FILE_G) {
        through = zug_square_make(ZUG_FILE_F, zug_square_rank(home));
    } else {
        through = zug_square_make(ZUG_FILE_D, zug_square_rank(home));
    }

    if (zug_position_square_attacked(pos, home, foe)) {
        return false;
    }
    if (zug_position_square_attacked(pos, through, foe)) {
        return false;
    }
    if (zug_position_square_attacked(pos, king_to, foe)) {
        return false;
    }
    return true;
}

bool zug_move_is_legal(const ZugPosition *pos, ZugMove move)
{
    ZugColor mover;
    ZugColor foe;

    assert(pos != NULL);

    mover = pos->side_to_move;
    foe = (ZugColor)(mover ^ 1);

    if (zug_move_kind(move) == ZUG_MOVE_KIND_CASTLING) {
        return castling_path_safe(pos, mover, zug_move_to(move));
    }

    {
        ZugPosition after;
        ZugUndo undo;
        ZugSquare king_square;

        after = *pos;
        zug_position_make(&after, move, &undo);
        king_square = zug_bb_lsb(after.colors[mover] & after.pieces[ZUG_KING]);
        assert(king_square != ZUG_SQUARE_NONE); /* valid positions hold a
                                                 * king of each color */
        return !zug_position_square_attacked(&after, king_square, foe);
    }
}

size_t zug_move_gen_legal(const ZugPosition *pos, ZugMove *moves, size_t max)
{
    size_t generated;
    size_t kept;

    assert(pos != NULL);
    assert(moves != NULL);

    if (max == 0) {
        return 0;
    }

    generated = zug_move_gen(pos, moves, max);
    kept = 0;
    for (size_t i = 0; i < generated; ++i) {
        if (zug_move_is_legal(pos, moves[i])) {
            moves[kept] = moves[i];
            ++kept;
        }
    }
    return kept;
}
