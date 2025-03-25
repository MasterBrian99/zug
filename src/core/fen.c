#include "zug/fen.h"

#include <assert.h>
#include <limits.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "zug/bitboard.h"
#include "zug/hash.h"
#include "zug/position.h"
#include "zug/types.h"

enum {
    ZUG_FEN_FIELD_COUNT = 6,
    ZUG_FEN_PLACEMENT_STRING_SIZE = 72, /* 8 ranks * 8 + 7 slashes + NUL */
    ZUG_FEN_COUNTER_STRING_SIZE = 16,
};

static bool fen_fail(ZugFenError *error, ZugFenError code)
{
    if (error != NULL) {
        *error = code;
    }
    return false;
}

static bool is_fen_space(char c)
{
    return c == ' ' || c == '\t' || c == '\n' || c == '\v' || c == '\f' ||
           c == '\r';
}

/* Reject NULL, empty, and whitespace-only input. */
static bool has_content(const char *fen)
{
    if (fen == NULL || fen[0] == '\0') {
        return false;
    }
    for (const char *p = fen; *p != '\0'; ++p) {
        if (!is_fen_space(*p)) {
            return true;
        }
    }
    return false;
}

/* Split into exactly six non-empty fields separated by exactly one
 * space each; reject leading spaces, double spaces, trailing spaces,
 * and wrong field counts. */
static bool split_fields(const char *fen,
                         const char *fields[ZUG_FEN_FIELD_COUNT],
                         size_t lengths[ZUG_FEN_FIELD_COUNT])
{
    size_t count = 0;
    const char *p = fen;

    if (*p == ' ') {
        return false;
    }
    for (;;) {
        const char *start = p;
        size_t length;

        while (*p != '\0' && *p != ' ') {
            ++p;
        }
        length = (size_t)(p - start);
        if (length == 0 || count == ZUG_FEN_FIELD_COUNT) {
            return false;
        }
        fields[count] = start;
        lengths[count] = length;
        ++count;
        if (*p == '\0') {
            break;
        }
        ++p;
    }
    return count == ZUG_FEN_FIELD_COUNT;
}

static void init_position(ZugPosition *pos)
{
    memset(pos, 0, sizeof(*pos));
    for (int square = 0; square < ZUG_SQUARE_COUNT; ++square) {
        pos->mailbox[square] = ZUG_PIECE_NONE;
    }
}

static void place_piece(ZugPosition *pos, ZugSquare square, ZugPiece piece)
{
    ZugBitboard bit = zug_bb_square(square);

    pos->mailbox[square] = piece;
    pos->pieces[zug_piece_type(piece)] |= bit;
    pos->colors[zug_piece_color(piece)] |= bit;
    pos->occupancy |= bit;
}

/* Eight ranks separated by '/', rank 8 first; each rank describes
 * exactly eight squares. Rejects wrong rank counts, ranks that do not
 * sum to eight, the digits 0 and 9, adjacent digit runs, and any
 * character that is not a piece letter. */
static bool parse_placement(const char *field, size_t length, ZugPosition *pos)
{
    size_t i = 0;

    for (int rank_index = 0; rank_index < ZUG_RANK_COUNT; ++rank_index) {
        int file = 0;
        bool previous_was_digit = false;

        if (rank_index > 0) {
            if (i >= length || field[i] != '/') {
                return false;
            }
            ++i;
        }
        while (i < length && field[i] != '/') {
            char c = field[i];

            ++i;
            if (c >= '1' && c <= '8') {
                if (previous_was_digit) {
                    return false;
                }
                file += c - '0';
                previous_was_digit = true;
            } else {
                ZugPiece piece = zug_piece_from_char(c);
                ZugSquare square;

                if (piece == ZUG_PIECE_NONE || file >= ZUG_FILE_COUNT) {
                    return false;
                }
                square = zug_square_make(
                    (ZugFile)file, (ZugRank)((int)ZUG_RANK_8 - rank_index));
                place_piece(pos, square, piece);
                ++file;
                previous_was_digit = false;
            }
        }
        if (file != ZUG_FILE_COUNT) {
            return false;
        }
    }
    return i == length;
}

static bool parse_side_to_move(const char *field, size_t length, ZugColor *side)
{
    ZugColor color;

    if (length != 1) {
        return false;
    }
    color = zug_color_from_char(field[0]);
    if (color == ZUG_COLOR_NONE) {
        return false;
    }
    *side = color;
    return true;
}

/* '-' or a non-empty subset of KQkq in exactly that order, each
 * letter at most once. */
static bool parse_castling(const char *field, size_t length, uint8_t *rights)
{
    static const struct {
        char letter;
        uint8_t bit;
    } flags[4] = {
        {'K', ZUG_CASTLING_WHITE_KINGSIDE},
        {'Q', ZUG_CASTLING_WHITE_QUEENSIDE},
        {'k', ZUG_CASTLING_BLACK_KINGSIDE},
        {'q', ZUG_CASTLING_BLACK_QUEENSIDE},
    };
    uint8_t mask = 0;
    int next_index = 0;

    if (length == 1 && field[0] == '-') {
        *rights = 0;
        return true;
    }
    if (length == 0) {
        return false;
    }
    for (size_t i = 0; i < length; ++i) {
        int index = -1;

        for (int k = 0; k < 4; ++k) {
            if (flags[k].letter == field[i]) {
                index = k;
                break;
            }
        }
        if (index < next_index) {
            return false; /* unknown letter, wrong order, or duplicate */
        }
        mask |= flags[index].bit;
        next_index = index + 1;
    }
    *rights = mask;
    return true;
}

/* '-' or a square name on rank 3 or rank 6. */
static bool parse_en_passant(const char *field, size_t length,
                             ZugSquare *square)
{
    char name[3];
    ZugSquare parsed;
    ZugRank rank;

    if (length == 1 && field[0] == '-') {
        *square = ZUG_SQUARE_NONE;
        return true;
    }
    if (length != 2) {
        return false;
    }
    name[0] = field[0];
    name[1] = field[1];
    name[2] = '\0';
    parsed = zug_square_from_name(name);
    if (parsed == ZUG_SQUARE_NONE) {
        return false;
    }
    rank = zug_square_rank(parsed);
    if (rank != ZUG_RANK_3 && rank != ZUG_RANK_6) {
        return false;
    }
    *square = parsed;
    return true;
}

/* Decimal digits only, no sign, no leading zeros (a single '0' is
 * allowed), value fitting in int and at least minimum. */
static bool parse_counter(const char *field, size_t length, int minimum,
                          int *value)
{
    int result = 0;

    if (length == 0 || (length > 1 && field[0] == '0')) {
        return false;
    }
    for (size_t i = 0; i < length; ++i) {
        char c = field[i];
        int digit;

        if (c < '0' || c > '9') {
            return false;
        }
        digit = c - '0';
        if (result > (INT_MAX - digit) / 10) {
            return false;
        }
        result = result * 10 + digit;
    }
    if (result < minimum) {
        return false;
    }
    *value = result;
    return true;
}

static bool parse_fen(const char *fen, ZugPosition *pos, ZugFenError *error,
                      bool require_legality)
{
    const char *fields[ZUG_FEN_FIELD_COUNT];
    size_t lengths[ZUG_FEN_FIELD_COUNT];

    assert(pos != NULL);

    if (!has_content(fen)) {
        return fen_fail(error, ZUG_FEN_ERR_NULL_OR_EMPTY);
    }
    if (!split_fields(fen, fields, lengths)) {
        return fen_fail(error, ZUG_FEN_ERR_FIELD_COUNT);
    }

    init_position(pos);

    if (!parse_placement(fields[0], lengths[0], pos)) {
        return fen_fail(error, ZUG_FEN_ERR_PLACEMENT);
    }
    if (!parse_side_to_move(fields[1], lengths[1], &pos->side_to_move)) {
        return fen_fail(error, ZUG_FEN_ERR_SIDE_TO_MOVE);
    }
    if (!parse_castling(fields[2], lengths[2], &pos->castling_rights)) {
        return fen_fail(error, ZUG_FEN_ERR_CASTLING);
    }
    if (!parse_en_passant(fields[3], lengths[3], &pos->en_passant_square)) {
        return fen_fail(error, ZUG_FEN_ERR_EN_PASSANT);
    }
    if (!parse_counter(fields[4], lengths[4], 0, &pos->halfmove_clock)) {
        return fen_fail(error, ZUG_FEN_ERR_HALFMOVE);
    }
    if (!parse_counter(fields[5], lengths[5], 1, &pos->fullmove_number)) {
        return fen_fail(error, ZUG_FEN_ERR_FULLMOVE);
    }

    if (!zug_position_is_valid(pos)) {
        return fen_fail(error, ZUG_FEN_ERR_INVARIANTS);
    }
    if (require_legality && !zug_position_is_legal(pos)) {
        return fen_fail(error, ZUG_FEN_ERR_LEGALITY);
    }
    pos->hash = zug_position_hash(pos);
    if (error != NULL) {
        *error = ZUG_FEN_OK;
    }
    return true;
}

bool zug_fen_parse(const char *fen, ZugPosition *pos, ZugFenError *error)
{
    return parse_fen(fen, pos, error, false);
}

bool zug_fen_parse_legal(const char *fen, ZugPosition *pos, ZugFenError *error)
{
    return parse_fen(fen, pos, error, true);
}

const char *zug_fen_error_string(ZugFenError error)
{
    switch (error) {
    case ZUG_FEN_OK:
        return "valid FEN";
    case ZUG_FEN_ERR_NULL_OR_EMPTY:
        return "FEN is null, empty, or whitespace-only";
    case ZUG_FEN_ERR_FIELD_COUNT:
        return "FEN must have exactly six space-separated fields";
    case ZUG_FEN_ERR_PLACEMENT:
        return "invalid piece placement field";
    case ZUG_FEN_ERR_SIDE_TO_MOVE:
        return "side to move must be 'w' or 'b'";
    case ZUG_FEN_ERR_CASTLING:
        return "castling must be '-' or a subset of KQkq in order";
    case ZUG_FEN_ERR_EN_PASSANT:
        return "en passant must be '-' or a square on rank 3 or 6";
    case ZUG_FEN_ERR_HALFMOVE:
        return "halfmove clock must be decimal digits without sign or "
               "leading zeros";
    case ZUG_FEN_ERR_FULLMOVE:
        return "fullmove number must be decimal digits, at least 1, "
               "without sign or leading zeros";
    case ZUG_FEN_ERR_INVARIANTS:
        return "FEN parses but violates position invariants";
    case ZUG_FEN_ERR_LEGALITY:
        return "FEN parses structurally but violates the legality policy";
    }
    return "?";
}

/* Placement from the mailbox, rank 8 first, empty runs collapsed to
 * digits. Returns -1 if a mailbox entry is outside the valid piece
 * range. */
static int format_placement(const ZugPosition *pos, char *buf, size_t buf_size)
{
    size_t offset = 0;

    for (int rank_index = 0; rank_index < ZUG_RANK_COUNT; ++rank_index) {
        int empty_run = 0;

        if (rank_index > 0) {
            if (offset + 1 >= buf_size) {
                return -1;
            }
            buf[offset++] = '/';
        }
        for (int file = 0; file < ZUG_FILE_COUNT; ++file) {
            ZugSquare square = zug_square_make(
                (ZugFile)file, (ZugRank)((int)ZUG_RANK_8 - rank_index));
            ZugPiece piece = pos->mailbox[square];
            char letter;

            if (piece == ZUG_PIECE_NONE) {
                ++empty_run;
                continue;
            }
            letter = zug_piece_char(piece);
            if (letter == '?') {
                return -1; /* corrupted mailbox entry */
            }
            if (empty_run > 0) {
                if (offset + 1 >= buf_size) {
                    return -1;
                }
                buf[offset++] = (char)('0' + empty_run);
                empty_run = 0;
            }
            if (offset + 1 >= buf_size) {
                return -1;
            }
            buf[offset++] = letter;
        }
        if (empty_run > 0) {
            if (offset + 1 >= buf_size) {
                return -1;
            }
            buf[offset++] = (char)('0' + empty_run);
        }
    }
    buf[offset] = '\0';
    return (int)offset;
}

static void format_castling(uint8_t rights, char out[5])
{
    static const struct {
        uint8_t bit;
        char letter;
    } flags[4] = {
        {ZUG_CASTLING_WHITE_KINGSIDE, 'K'},
        {ZUG_CASTLING_WHITE_QUEENSIDE, 'Q'},
        {ZUG_CASTLING_BLACK_KINGSIDE, 'k'},
        {ZUG_CASTLING_BLACK_QUEENSIDE, 'q'},
    };
    size_t length = 0;

    for (size_t i = 0; i < 4; ++i) {
        if ((rights & flags[i].bit) != 0) {
            out[length++] = flags[i].letter;
        }
    }
    if (length == 0) {
        out[length++] = '-';
    }
    out[length] = '\0';
}

/* Append text to buf, keeping room for a terminating NUL. The NUL is
 * written by the caller (zug_fen_format) after all fields are
 * appended; the bounds check above guarantees room for it. */
static bool append_field(char *buf, size_t buf_size, size_t *offset,
                         const char *text)
{
    size_t length = strlen(text);

    if (*offset + length + 1 > buf_size) {
        return false;
    }
    // NOLINTNEXTLINE(bugprone-not-null-terminated-result)
    memcpy(buf + *offset, text, length);
    *offset += length;
    return true;
}

int zug_fen_format(const ZugPosition *pos, char *buf, size_t buf_size)
{
    char placement[ZUG_FEN_PLACEMENT_STRING_SIZE];
    char castling[5];
    char side[2];
    char counter[ZUG_FEN_COUNTER_STRING_SIZE];
    const char *en_passant;
    size_t offset = 0;

    if (pos == NULL || buf == NULL || buf_size == 0) {
        return -1;
    }
    if (pos->side_to_move != ZUG_WHITE && pos->side_to_move != ZUG_BLACK) {
        return -1;
    }
    if ((pos->castling_rights & 0xF0u) != 0) {
        return -1;
    }
    if (pos->halfmove_clock < 0 || pos->fullmove_number < 1) {
        return -1;
    }
    if (pos->en_passant_square != ZUG_SQUARE_NONE) {
        ZugRank rank;

        if (!zug_square_is_valid(pos->en_passant_square)) {
            return -1;
        }
        rank = zug_square_rank(pos->en_passant_square);
        if (rank != ZUG_RANK_3 && rank != ZUG_RANK_6) {
            return -1;
        }
    }

    if (format_placement(pos, placement, sizeof(placement)) < 0) {
        return -1;
    }
    if (!append_field(buf, buf_size, &offset, placement)) {
        return -1;
    }

    side[0] = zug_color_char(pos->side_to_move);
    side[1] = '\0';
    if (!append_field(buf, buf_size, &offset, " ") ||
        !append_field(buf, buf_size, &offset, side)) {
        return -1;
    }

    format_castling(pos->castling_rights, castling);
    if (!append_field(buf, buf_size, &offset, " ") ||
        !append_field(buf, buf_size, &offset, castling)) {
        return -1;
    }

    if (pos->en_passant_square == ZUG_SQUARE_NONE) {
        en_passant = "-";
    } else {
        en_passant = zug_square_name(pos->en_passant_square);
    }
    if (!append_field(buf, buf_size, &offset, " ") ||
        !append_field(buf, buf_size, &offset, en_passant)) {
        return -1;
    }

    snprintf(counter, sizeof(counter), "%d", pos->halfmove_clock);
    if (!append_field(buf, buf_size, &offset, " ") ||
        !append_field(buf, buf_size, &offset, counter)) {
        return -1;
    }

    snprintf(counter, sizeof(counter), "%d", pos->fullmove_number);
    if (!append_field(buf, buf_size, &offset, " ") ||
        !append_field(buf, buf_size, &offset, counter)) {
        return -1;
    }

    buf[offset] = '\0';
    return (int)offset;
}
