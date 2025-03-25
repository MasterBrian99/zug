#include "zug/format.h"

#include <assert.h>
#include <stdio.h>

#include "zug/bitboard.h"
#include "zug/position.h"
#include "zug/types.h"

/* Shared 8x8 grid layout for board and bitboard renderings. cells is
 * indexed by square (a1 first); rank 8 is printed first. */
static int format_grid(const char cells[ZUG_SQUARE_COUNT], char *buf,
                       size_t buf_size)
{
    size_t offset = 0;

    assert(cells != NULL);
    if (buf == NULL || buf_size == 0) {
        return -1;
    }

    for (int rank = ZUG_RANK_COUNT - 1; rank >= ZUG_RANK_1; --rank) {
        char row[ZUG_FILE_COUNT * 2];
        int written;

        for (int file = 0; file < ZUG_FILE_COUNT; ++file) {
            /* rank/file are bounded 0..7 here, so the int product is
             * at most 63 and cannot overflow on widening. */
            // NOLINTNEXTLINE(bugprone-implicit-widening-of-multiplication-result)
            row[file * 2] = cells[rank * ZUG_FILE_COUNT + file];
            if (file < ZUG_FILE_COUNT - 1) {
                row[file * 2 + 1] = ' ';
            }
        }
        row[ZUG_FILE_COUNT * 2 - 1] = '\0';

        written = snprintf(buf + offset, buf_size - offset, "%d | %s\n",
                           rank + 1, row);
        if (written < 0 || (size_t)written >= buf_size - offset) {
            return -1;
        }
        offset += (size_t)written;
    }

    {
        int written = snprintf(buf + offset, buf_size - offset,
                               "   +---------------\n"
                               "    a b c d e f g h\n");
        if (written < 0 || (size_t)written >= buf_size - offset) {
            return -1;
        }
        offset += (size_t)written;
    }

    return (int)offset;
}

int zug_format_board(const ZugPosition *pos, char *buf, size_t buf_size)
{
    char cells[ZUG_SQUARE_COUNT];

    if (pos == NULL) {
        return -1;
    }
    for (int square = 0; square < ZUG_SQUARE_COUNT; ++square) {
        ZugPiece piece = pos->mailbox[square];

        if (piece == ZUG_PIECE_NONE) {
            cells[square] = '.';
        } else {
            cells[square] = zug_piece_char(piece);
        }
    }
    return format_grid(cells, buf, buf_size);
}

int zug_format_bitboard(ZugBitboard bb, char *buf, size_t buf_size)
{
    char cells[ZUG_SQUARE_COUNT];

    for (int square = 0; square < ZUG_SQUARE_COUNT; ++square) {
        cells[square] = zug_bb_test(bb, (ZugSquare)square) ? '1' : '.';
    }
    return format_grid(cells, buf, buf_size);
}

static void castling_string(uint8_t rights, char out[5])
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

int zug_format_status(const ZugPosition *pos, char *buf, size_t buf_size)
{
    char castling[5];
    const char *en_passant;
    int written;

    if (pos == NULL || buf == NULL || buf_size == 0) {
        return -1;
    }

    castling_string(pos->castling_rights, castling);
    if (pos->en_passant_square == ZUG_SQUARE_NONE) {
        en_passant = "-";
    } else {
        en_passant = zug_square_name(pos->en_passant_square);
    }

    written = snprintf(buf, buf_size,
                       "Side to move:    %s\n"
                       "Castling rights: %s\n"
                       "En passant:      %s\n"
                       "Halfmove clock:  %d\n"
                       "Fullmove number: %d\n",
                       zug_color_name(pos->side_to_move), castling, en_passant,
                       pos->halfmove_clock, pos->fullmove_number);
    if (written < 0 || (size_t)written >= buf_size) {
        return -1;
    }
    return written;
}
