#ifndef ZUG_FORMAT_H
#define ZUG_FORMAT_H

/*
 * Chess-aware text rendering shared by all frontends. Board and
 * bitboard renderings use the same layout: rank 8 at top, rank 1 at
 * bottom, files a-h labeled, e.g.
 *
 *     8 | r n b q k b n r
 *     ...
 *     1 | R N B Q K B N R
 *        +---------------
 *         a b c d e f g h
 *
 * Output is deterministic for a given input.
 */

#include <stddef.h>

#include "zug/bitboard.h"
#include "zug/position.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Large enough for any board, bitboard, or status rendering. */
enum {
    ZUG_BOARD_STRING_SIZE = 256,
    ZUG_STATUS_STRING_SIZE = 160,
};

/* Render the mailbox as an 8x8 board: PNBRQK for white, pnbrqk for
 * black, '.' for empty, '?' for a mailbox entry outside the valid
 * piece range. Returns the number of characters written excluding the
 * terminating NUL, or -1 if pos or buf is NULL or buf_size is too
 * small (buffer contents are unspecified on failure). */
int zug_format_board(const ZugPosition *pos, char *buf, size_t buf_size);

/* Render a bitboard as an 8x8 grid: '1' for set bits, '.' otherwise.
 * Return convention matches zug_format_board. */
int zug_format_bitboard(ZugBitboard bb, char *buf, size_t buf_size);

/* Render a concise status block: side to move, castling rights
 * (KQkq letters or '-'), en passant square (or '-'), halfmove clock,
 * fullmove number. Return convention matches zug_format_board. */
int zug_format_status(const ZugPosition *pos, char *buf, size_t buf_size);

#ifdef __cplusplus
}
#endif

#endif
