#include "zug/move.h"

#include <assert.h>
#include <stddef.h>
#include <string.h>

#include "castling.h"
#include "zug/attacks.h"
#include "zug/bitboard.h"
#include "zug/hash.h"
#include "zug/position.h"
#include "zug/types.h"

/* ---- encoding ---- */

ZugSquare zug_move_from(ZugMove move)
{
    return (ZugSquare)(move & 0x3Fu);
}

ZugSquare zug_move_to(ZugMove move)
{
    return (ZugSquare)((move >> 6) & 0x3Fu);
}

ZugMoveKind zug_move_kind(ZugMove move)
{
    return (ZugMoveKind)((move >> 12) & 0x7u);
}

ZugPieceType zug_move_promotion(ZugMove move)
{
    if ((ZugMoveKind)((move >> 12) & 0x7u) != ZUG_MOVE_KIND_PROMOTION) {
        return ZUG_PIECE_TYPE_NONE;
    }
    return (ZugPieceType)((int)ZUG_KNIGHT + (int)((move >> 15) & 0x3u));
}

ZugMove zug_move_make(ZugSquare from, ZugSquare to, ZugMoveKind kind,
                      ZugPieceType promotion)
{
    ZugMove move;

    assert(zug_square_is_valid((int)from));
    assert(zug_square_is_valid((int)to));
    assert(from != to);
    assert(kind >= ZUG_MOVE_KIND_QUIET && kind < ZUG_MOVE_KIND_COUNT);
    assert((kind == ZUG_MOVE_KIND_PROMOTION) ==
           (promotion == ZUG_KNIGHT || promotion == ZUG_BISHOP ||
            promotion == ZUG_ROOK || promotion == ZUG_QUEEN));

    move = (ZugMove)((uint32_t)from | ((uint32_t)to << 6) |
                     ((uint32_t)kind << 12));
    if (kind == ZUG_MOVE_KIND_PROMOTION) {
        move = (ZugMove)((uint32_t)move |
                         ((uint32_t)(promotion - ZUG_KNIGHT) << 15));
    }
    return move;
}

bool zug_move_is_none(ZugMove move)
{
    return move == ZUG_MOVE_NONE;
}

bool zug_move_is_capture(const ZugPosition *pos, ZugMove move)
{
    assert(pos != NULL);

    if (zug_move_kind(move) == ZUG_MOVE_KIND_EN_PASSANT) {
        return true;
    }
    return pos->mailbox[zug_move_to(move)] != ZUG_PIECE_NONE;
}

int zug_move_name(ZugMove move, char *buf, size_t buf_size)
{
    ZugSquare from = zug_move_from(move);
    ZugSquare to = zug_move_to(move);
    ZugMoveKind kind = zug_move_kind(move);
    ZugPieceType promotion = zug_move_promotion(move);
    const char *from_name;
    const char *to_name;

    if (buf == NULL || buf_size == 0) {
        return -1;
    }
    if (!zug_square_is_valid((int)from) || !zug_square_is_valid((int)to) ||
        from == to || kind >= ZUG_MOVE_KIND_COUNT) {
        return -1;
    }

    from_name = zug_square_name(from);
    to_name = zug_square_name(to);

    if (kind == ZUG_MOVE_KIND_PROMOTION) {
        if (promotion != ZUG_KNIGHT && promotion != ZUG_BISHOP &&
            promotion != ZUG_ROOK && promotion != ZUG_QUEEN) {
            return -1;
        }
        if (buf_size < ZUG_MOVE_NAME_SIZE) {
            return -1;
        }
        buf[0] = from_name[0];
        buf[1] = from_name[1];
        buf[2] = to_name[0];
        buf[3] = to_name[1];
        buf[4] = zug_piece_type_char(promotion);
        buf[5] = '\0';
        return 5;
    }

    if (buf_size < 5) {
        return -1;
    }
    buf[0] = from_name[0];
    buf[1] = from_name[1];
    buf[2] = to_name[0];
    buf[3] = to_name[1];
    buf[4] = '\0';
    return 4;
}

/* ---- parsing ---- */

static bool parse_fail(ZugMoveParseError *error, ZugMoveParseError code)
{
    if (error != NULL) {
        *error = code;
    }
    return false;
}

static ZugSquare square_from_chars(const char *text)
{
    char name[3];

    name[0] = text[0];
    name[1] = text[1];
    name[2] = '\0';
    return zug_square_from_name(name);
}

static ZugPieceType promotion_from_letter(char letter)
{
    switch (letter) {
    case 'n':
        return ZUG_KNIGHT;
    case 'b':
        return ZUG_BISHOP;
    case 'r':
        return ZUG_ROOK;
    case 'q':
        return ZUG_QUEEN;
    default:
        return ZUG_PIECE_TYPE_NONE;
    }
}

/* Castling feasibility lives in src/core/castling.c (shared with
 * src/core/movegen.c; see castling.h). */

bool zug_move_parse(const char *text, const ZugPosition *pos, ZugMove *move,
                    ZugMoveParseError *error)
{
    size_t length;
    ZugSquare from;
    ZugSquare to;
    ZugColor mover;
    ZugPiece piece;
    ZugPieceType type;
    ZugPieceType promotion = ZUG_PIECE_TYPE_NONE;
    ZugMoveKind kind = ZUG_MOVE_KIND_QUIET;
    int file_diff;
    int rank_diff;
    int direction;
    bool has_promotion_letter;
    char promotion_letter = '\0';

    assert(pos != NULL);
    assert(move != NULL);

    if (text == NULL) {
        return parse_fail(error, ZUG_MOVE_PARSE_ERR_SYNTAX);
    }
    length = strlen(text);
    if (length != 4 && length != 5) {
        return parse_fail(error, ZUG_MOVE_PARSE_ERR_SYNTAX);
    }
    from = square_from_chars(text);
    to = square_from_chars(text + 2);
    if (from == ZUG_SQUARE_NONE || to == ZUG_SQUARE_NONE) {
        return parse_fail(error, ZUG_MOVE_PARSE_ERR_SYNTAX);
    }
    if (from == to) {
        return parse_fail(error, ZUG_MOVE_PARSE_ERR_SYNTAX);
    }
    has_promotion_letter = (length == 5);
    if (has_promotion_letter) {
        promotion_letter = text[4];
        if (promotion_letter != 'n' && promotion_letter != 'b' &&
            promotion_letter != 'r' && promotion_letter != 'q') {
            return parse_fail(error, ZUG_MOVE_PARSE_ERR_SYNTAX);
        }
    }

    mover = pos->side_to_move;
    piece = pos->mailbox[from];
    if (piece == ZUG_PIECE_NONE || zug_piece_color(piece) != mover) {
        return parse_fail(error, ZUG_MOVE_PARSE_ERR_ILLEGAL);
    }
    if (pos->mailbox[to] != ZUG_PIECE_NONE &&
        zug_piece_color(pos->mailbox[to]) == mover) {
        return parse_fail(error, ZUG_MOVE_PARSE_ERR_ILLEGAL);
    }

    type = zug_piece_type(piece);
    direction = (mover == ZUG_WHITE) ? 1 : -1;
    file_diff = (int)zug_square_file(to) - (int)zug_square_file(from);
    rank_diff = (int)zug_square_rank(to) - (int)zug_square_rank(from);

    switch (type) {
    case ZUG_PAWN: {
        int from_rank = (int)zug_square_rank(from);
        int to_rank = (int)zug_square_rank(to);
        int home_rank =
            (mover == ZUG_WHITE) ? (int)ZUG_RANK_2 : (int)ZUG_RANK_7;
        int last_rank =
            (mover == ZUG_WHITE) ? (int)ZUG_RANK_8 : (int)ZUG_RANK_1;
        bool push_one = file_diff == 0 && rank_diff == direction;
        bool push_two = file_diff == 0 && rank_diff == 2 * direction;
        bool diagonal =
            (file_diff == 1 || file_diff == -1) && rank_diff == direction;

        /* Promotion letter accepted iff a pawn reaches the last rank,
         * and required for a pawn that does. */
        if (has_promotion_letter != (to_rank == last_rank)) {
            return parse_fail(error, ZUG_MOVE_PARSE_ERR_ILLEGAL);
        }
        if (push_one) {
            if (pos->mailbox[to] != ZUG_PIECE_NONE) {
                return parse_fail(error, ZUG_MOVE_PARSE_ERR_ILLEGAL);
            }
        } else if (push_two) {
            ZugSquare skipped =
                (ZugSquare)((int)from + direction * (int)ZUG_FILE_COUNT);

            if (from_rank != home_rank || pos->mailbox[to] != ZUG_PIECE_NONE ||
                pos->mailbox[skipped] != ZUG_PIECE_NONE) {
                return parse_fail(error, ZUG_MOVE_PARSE_ERR_ILLEGAL);
            }
        } else if (diagonal) {
            if (to != pos->en_passant_square &&
                (pos->mailbox[to] == ZUG_PIECE_NONE ||
                 zug_piece_color(pos->mailbox[to]) == mover)) {
                return parse_fail(error, ZUG_MOVE_PARSE_ERR_ILLEGAL);
            }
        } else {
            return parse_fail(error, ZUG_MOVE_PARSE_ERR_ILLEGAL);
        }

        if (to_rank == last_rank) {
            kind = ZUG_MOVE_KIND_PROMOTION;
            promotion = promotion_from_letter(promotion_letter);
        } else if (push_two) {
            kind = ZUG_MOVE_KIND_DOUBLE_PUSH;
        } else if (to == pos->en_passant_square) {
            kind = ZUG_MOVE_KIND_EN_PASSANT;
        } else {
            kind = ZUG_MOVE_KIND_QUIET;
        }
        break;
    }
    case ZUG_KNIGHT:
        if (has_promotion_letter ||
            !zug_bb_test(zug_attacks_knight(from), to)) {
            return parse_fail(error, ZUG_MOVE_PARSE_ERR_ILLEGAL);
        }
        break;
    case ZUG_BISHOP:
        if (has_promotion_letter ||
            !zug_bb_test(zug_attacks_bishop(from, pos->occupancy), to)) {
            return parse_fail(error, ZUG_MOVE_PARSE_ERR_ILLEGAL);
        }
        break;
    case ZUG_ROOK:
        if (has_promotion_letter ||
            !zug_bb_test(zug_attacks_rook(from, pos->occupancy), to)) {
            return parse_fail(error, ZUG_MOVE_PARSE_ERR_ILLEGAL);
        }
        break;
    case ZUG_QUEEN:
        if (has_promotion_letter ||
            !zug_bb_test(zug_attacks_queen(from, pos->occupancy), to)) {
            return parse_fail(error, ZUG_MOVE_PARSE_ERR_ILLEGAL);
        }
        break;
    case ZUG_KING:
        if (has_promotion_letter) {
            return parse_fail(error, ZUG_MOVE_PARSE_ERR_ILLEGAL);
        }
        if (zug_bb_test(zug_attacks_king(from), to)) {
            break; /* quiet one-square king move */
        }
        if ((file_diff == 2 || file_diff == -2) && rank_diff == 0) {
            if (!zug_castling_available(pos, mover, from, to)) {
                return parse_fail(error, ZUG_MOVE_PARSE_ERR_ILLEGAL);
            }
            kind = ZUG_MOVE_KIND_CASTLING;
            break;
        }
        return parse_fail(error, ZUG_MOVE_PARSE_ERR_ILLEGAL);
    case ZUG_PIECE_TYPE_COUNT:
    case ZUG_PIECE_TYPE_NONE:
        return parse_fail(error, ZUG_MOVE_PARSE_ERR_ILLEGAL);
    }

    if (kind == ZUG_MOVE_KIND_PROMOTION) {
        *move = zug_move_make(from, to, kind, promotion);
    } else {
        *move = zug_move_make(from, to, kind, ZUG_PIECE_TYPE_NONE);
    }
    if (error != NULL) {
        *error = ZUG_MOVE_PARSE_OK;
    }
    return true;
}

/* ---- make/unmake ---- */

/* Keep mailbox, piece-type bitboards, color bitboards, and occupancy
 * in agreement (mirrors src/core/position.c). */
static void remove_piece(ZugPosition *pos, ZugSquare square, ZugPiece piece)
{
    ZugBitboard bit = zug_bb_square(square);

    pos->mailbox[square] = ZUG_PIECE_NONE;
    pos->pieces[zug_piece_type(piece)] &= ~bit;
    pos->colors[zug_piece_color(piece)] &= ~bit;
    pos->occupancy &= ~bit;
}

static void place_piece(ZugPosition *pos, ZugSquare square, ZugPiece piece)
{
    ZugBitboard bit = zug_bb_square(square);

    pos->mailbox[square] = piece;
    pos->pieces[zug_piece_type(piece)] |= bit;
    pos->colors[zug_piece_color(piece)] |= bit;
    pos->occupancy |= bit;
}

/* Castling rook geometry derived from the king's destination: kingside
 * (g-file) moves the corner rook to the f-file; queenside (c-file)
 * moves it to the d-file. */
static void castling_rook_squares(ZugColor mover, ZugSquare king_to,
                                  ZugSquare *corner, ZugSquare *rook_square)
{
    if (zug_square_file(king_to) == ZUG_FILE_G) {
        *corner = (mover == ZUG_WHITE) ? ZUG_SQUARE_H1 : ZUG_SQUARE_H8;
        *rook_square = (mover == ZUG_WHITE) ? ZUG_SQUARE_F1 : ZUG_SQUARE_F8;
    } else {
        *corner = (mover == ZUG_WHITE) ? ZUG_SQUARE_A1 : ZUG_SQUARE_A8;
        *rook_square = (mover == ZUG_WHITE) ? ZUG_SQUARE_D1 : ZUG_SQUARE_D8;
    }
}

/* The castling right owned by the rook on a corner square, or 0. */
static uint8_t castling_right_bit(ZugSquare square)
{
    if (square == ZUG_SQUARE_A1) {
        return (uint8_t)ZUG_CASTLING_WHITE_QUEENSIDE;
    }
    if (square == ZUG_SQUARE_H1) {
        return (uint8_t)ZUG_CASTLING_WHITE_KINGSIDE;
    }
    if (square == ZUG_SQUARE_A8) {
        return (uint8_t)ZUG_CASTLING_BLACK_QUEENSIDE;
    }
    if (square == ZUG_SQUARE_H8) {
        return (uint8_t)ZUG_CASTLING_BLACK_KINGSIDE;
    }
    return 0;
}

void zug_position_make(ZugPosition *pos, ZugMove move, ZugUndo *undo)
{
    ZugSquare from = zug_move_from(move);
    ZugSquare to = zug_move_to(move);
    ZugMoveKind kind = zug_move_kind(move);
    ZugPieceType promotion = zug_move_promotion(move);
    ZugColor mover = pos->side_to_move;
    ZugPiece moving = pos->mailbox[from];
    ZugPiece captured = ZUG_PIECE_NONE;
    uint64_t hash;
    int step;

    assert(pos != NULL);
    assert(undo != NULL);
    assert(move != ZUG_MOVE_NONE);
    assert(zug_square_is_valid((int)from));
    assert(zug_square_is_valid((int)to));
    assert(from != to);
    assert(kind >= ZUG_MOVE_KIND_QUIET && kind < ZUG_MOVE_KIND_COUNT);
    assert((kind == ZUG_MOVE_KIND_PROMOTION) ==
           (promotion == ZUG_KNIGHT || promotion == ZUG_BISHOP ||
            promotion == ZUG_ROOK || promotion == ZUG_QUEEN));
    assert(moving != ZUG_PIECE_NONE);
    assert(zug_piece_color(moving) == mover);

    switch (kind) {
    case ZUG_MOVE_KIND_DOUBLE_PUSH:
    case ZUG_MOVE_KIND_EN_PASSANT:
    case ZUG_MOVE_KIND_PROMOTION:
        assert(zug_piece_type(moving) == ZUG_PAWN);
        break;
    case ZUG_MOVE_KIND_CASTLING:
        assert(zug_piece_type(moving) == ZUG_KING);
        break;
    case ZUG_MOVE_KIND_QUIET:
    case ZUG_MOVE_KIND_COUNT:
        break; /* ZUG_MOVE_KIND_COUNT cannot pass the assert above */
    }
    if (kind == ZUG_MOVE_KIND_PROMOTION) {
        assert(zug_square_rank(to) ==
               (mover == ZUG_WHITE ? ZUG_RANK_8 : ZUG_RANK_1));
    }
    if (kind == ZUG_MOVE_KIND_DOUBLE_PUSH) {
        assert(zug_square_file(from) == zug_square_file(to));
        assert(zug_square_rank(to) - zug_square_rank(from) ==
               (mover == ZUG_WHITE ? 2 : -2));
    }
    if (kind == ZUG_MOVE_KIND_EN_PASSANT) {
        assert(to == pos->en_passant_square);
    }

    step = (mover == ZUG_WHITE) ? (int)ZUG_FILE_COUNT : -(int)ZUG_FILE_COUNT;

    undo->hash = pos->hash;
    undo->castling_rights = pos->castling_rights;
    undo->en_passant_square = pos->en_passant_square;
    undo->halfmove_clock = pos->halfmove_clock;

    /* Incremental Zobrist update (see zug/hash.h): the side to move
     * always flips, so XOR the side key exactly once; XOR out the
     * pre-move castling-rights key and — only when the FIDE rule makes
     * it active in the pre-move position (zug_position_ep_key_active,
     * applied identically here and in zug_position_hash) — the
     * pre-move en-passant key (the post-move keys are XORed in after
     * the fields change below); and XOR each piece motion as it
     * happens. The deltas mirror the board transitions exactly, so
     * pos->hash equals zug_position_hash(pos) after the call. */
    hash = pos->hash ^ zug_zobrist_side_to_move() ^
           zug_zobrist_castling(pos->castling_rights);
    if (pos->en_passant_square != ZUG_SQUARE_NONE &&
        zug_position_ep_key_active(pos)) {
        hash ^= zug_zobrist_en_passant(zug_square_file(pos->en_passant_square));
    }

    if (kind == ZUG_MOVE_KIND_EN_PASSANT) {
        ZugSquare captured_square = (ZugSquare)((int)to - step);

        captured = pos->mailbox[captured_square];
        assert(captured != ZUG_PIECE_NONE);
        assert(zug_piece_color(captured) != mover);
        assert(zug_piece_type(captured) == ZUG_PAWN);
        hash ^= zug_zobrist_piece(captured, captured_square);
        remove_piece(pos, captured_square, captured);
    } else if (pos->mailbox[to] != ZUG_PIECE_NONE) {
        captured = pos->mailbox[to];
        hash ^= zug_zobrist_piece(captured, to);
        remove_piece(pos, to, captured);
    }
    undo->captured = captured;

    hash ^= zug_zobrist_piece(moving, from);
    remove_piece(pos, from, moving);
    switch (kind) {
    case ZUG_MOVE_KIND_CASTLING: {
        ZugSquare corner;
        ZugSquare rook_square;
        ZugPiece rook;

        hash ^= zug_zobrist_piece(moving, to);
        place_piece(pos, to, moving);
        castling_rook_squares(mover, to, &corner, &rook_square);
        rook = pos->mailbox[corner];
        assert(rook == zug_piece_make(mover, ZUG_ROOK));
        hash ^= zug_zobrist_piece(rook, corner);
        remove_piece(pos, corner, rook);
        hash ^= zug_zobrist_piece(rook, rook_square);
        place_piece(pos, rook_square, rook);
        break;
    }
    case ZUG_MOVE_KIND_PROMOTION:
        hash ^= zug_zobrist_piece(zug_piece_make(mover, promotion), to);
        place_piece(pos, to, zug_piece_make(mover, promotion));
        break;
    case ZUG_MOVE_KIND_QUIET:
    case ZUG_MOVE_KIND_DOUBLE_PUSH:
    case ZUG_MOVE_KIND_EN_PASSANT:
        hash ^= zug_zobrist_piece(moving, to);
        place_piece(pos, to, moving);
        break;
    case ZUG_MOVE_KIND_COUNT:
        break; /* unreachable; the kind-range assert above failed first */
    }

    {
        int rights = (int)pos->castling_rights;

        if (zug_piece_type(moving) == ZUG_KING) {
            rights &=
                ~(mover == ZUG_WHITE ? (int)(ZUG_CASTLING_WHITE_KINGSIDE |
                                             ZUG_CASTLING_WHITE_QUEENSIDE)
                                     : (int)(ZUG_CASTLING_BLACK_KINGSIDE |
                                             ZUG_CASTLING_BLACK_QUEENSIDE));
        }
        rights &= ~(int)castling_right_bit(from);
        rights &= ~(int)castling_right_bit(to);
        pos->castling_rights = (uint8_t)rights;
        hash ^= zug_zobrist_castling(pos->castling_rights);
    }

    /* Flip the side to move now: the double-push branch below must
     * evaluate the en-passant legality of the NEW position with the
     * OPPONENT to move (the capturer), and nothing between here and
     * the end of make reads side_to_move. */
    pos->side_to_move = (mover == ZUG_WHITE) ? ZUG_BLACK : ZUG_WHITE;

    if (kind == ZUG_MOVE_KIND_DOUBLE_PUSH) {
        /* The double-push asserts above guarantee from is on the
         * mover's home rank, so from+step is a rank-3/6 square; the
         * cast is provably in range (the analyzer cannot see through
         * the assert). */
        // NOLINTNEXTLINE(clang-analyzer-optin.core.EnumCastOutOfRange)
        pos->en_passant_square = (ZugSquare)((int)from + step);
        /* FIDE rule: the ep key participates only when an ep capture
         * is legal in the new position (zug_position_ep_key_active is
         * evaluated with the opponent to move). */
        if (zug_position_ep_key_active(pos)) {
            hash ^=
                zug_zobrist_en_passant(zug_square_file(pos->en_passant_square));
        }
    } else {
        pos->en_passant_square = ZUG_SQUARE_NONE;
    }

    if (zug_piece_type(moving) == ZUG_PAWN || captured != ZUG_PIECE_NONE) {
        pos->halfmove_clock = 0;
    } else {
        ++pos->halfmove_clock;
    }

    if (mover == ZUG_BLACK) {
        ++pos->fullmove_number;
    }
    pos->hash = hash;
}

void zug_position_unmake(ZugPosition *pos, ZugMove move, const ZugUndo *undo)
{
    ZugSquare from = zug_move_from(move);
    ZugSquare to = zug_move_to(move);
    ZugMoveKind kind = zug_move_kind(move);
    ZugColor mover;
    ZugPiece moving;
    int step;

    assert(pos != NULL);
    assert(undo != NULL);
    assert(move != ZUG_MOVE_NONE);
    assert(zug_square_is_valid((int)from));
    assert(zug_square_is_valid((int)to));
    assert(from != to);
    assert(kind >= ZUG_MOVE_KIND_QUIET && kind < ZUG_MOVE_KIND_COUNT);
    assert((kind == ZUG_MOVE_KIND_PROMOTION) ==
           (zug_move_promotion(move) == ZUG_KNIGHT ||
            zug_move_promotion(move) == ZUG_BISHOP ||
            zug_move_promotion(move) == ZUG_ROOK ||
            zug_move_promotion(move) == ZUG_QUEEN));

    mover = (pos->side_to_move == ZUG_WHITE) ? ZUG_BLACK : ZUG_WHITE;
    moving = pos->mailbox[to];
    assert(moving != ZUG_PIECE_NONE);
    assert(zug_piece_color(moving) == mover);

    pos->side_to_move = mover;
    if (mover == ZUG_BLACK) {
        assert(pos->fullmove_number > 1);
        --pos->fullmove_number;
    }

    step = (mover == ZUG_WHITE) ? (int)ZUG_FILE_COUNT : -(int)ZUG_FILE_COUNT;

    remove_piece(pos, to, moving);
    if (kind == ZUG_MOVE_KIND_PROMOTION) {
        place_piece(pos, from, zug_piece_make(mover, ZUG_PAWN));
    } else {
        place_piece(pos, from, moving);
    }

    switch (kind) {
    case ZUG_MOVE_KIND_CASTLING: {
        ZugSquare corner;
        ZugSquare rook_square;
        ZugPiece rook;

        castling_rook_squares(mover, to, &corner, &rook_square);
        rook = pos->mailbox[rook_square];
        assert(rook == zug_piece_make(mover, ZUG_ROOK));
        remove_piece(pos, rook_square, rook);
        place_piece(pos, corner, rook);
        break;
    }
    case ZUG_MOVE_KIND_EN_PASSANT:
        assert(undo->captured != ZUG_PIECE_NONE);
        assert(zug_piece_color(undo->captured) != mover);
        assert(zug_piece_type(undo->captured) == ZUG_PAWN);
        place_piece(pos, (ZugSquare)((int)to - step), undo->captured);
        break;
    case ZUG_MOVE_KIND_QUIET:
    case ZUG_MOVE_KIND_DOUBLE_PUSH:
    case ZUG_MOVE_KIND_PROMOTION:
        if (undo->captured != ZUG_PIECE_NONE) {
            place_piece(pos, to, undo->captured);
        }
        break;
    case ZUG_MOVE_KIND_COUNT:
        break; /* unreachable; the kind-range assert above failed first */
    }

    pos->castling_rights = undo->castling_rights;
    pos->en_passant_square = undo->en_passant_square;
    pos->halfmove_clock = undo->halfmove_clock;
    pos->hash = undo->hash;
}
