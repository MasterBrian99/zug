#ifndef ZUG_FEN_H
#define ZUG_FEN_H

/*
 * FEN (Forsyth-Edwards Notation) parsing and serialization.
 *
 * Parsing accepts a strict canonical subset of FEN: exactly six
 * fields separated by exactly one ASCII space each, with no leading
 * or trailing whitespace:
 *
 *     <placement> <side> <castling> <en-passant> <halfmove> <fullmove>
 *
 *   - placement: eight ranks (rank 8 first) of piece letters
 *     PNBRQKpnbrqk and digits 1..8, each rank describing exactly
 *     eight squares; digits 0/9, adjacent digit runs, and any other
 *     character are rejected;
 *   - side: exactly 'w' or 'b';
 *   - castling: '-' or a non-empty subset of KQkq in exactly that
 *     order, each letter at most once;
 *   - en passant: '-' or a square on rank 3 or rank 6;
 *   - halfmove clock: decimal digits, no sign, no leading zeros,
 *     fitting in int;
 *   - fullmove number: same rules, value at least 1.
 *
 * After the syntax checks, zug_position_is_valid is the final gate for
 * zug_fen_parse, so every successfully parsed FEN yields a structurally
 * valid position. Castling rights and en passant semantics are intentionally
 * not checked by that API.
 *
 * Serialization is canonical, so every accepted FEN string round-
 * trips exactly: zug_fen_format(zug_fen_parse(s)) == s.
 *
 * No dynamic allocation; parsing is a pure function of its input.
 */

#include <stdbool.h>
#include <stddef.h>

#include "zug/position.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    ZUG_FEN_OK = 0,
    ZUG_FEN_ERR_NULL_OR_EMPTY, /* NULL, empty, or whitespace-only input */
    ZUG_FEN_ERR_FIELD_COUNT,   /* wrong number of fields or bad spacing */
    ZUG_FEN_ERR_PLACEMENT,
    ZUG_FEN_ERR_SIDE_TO_MOVE,
    ZUG_FEN_ERR_CASTLING,
    ZUG_FEN_ERR_EN_PASSANT,
    ZUG_FEN_ERR_HALFMOVE,
    ZUG_FEN_ERR_FULLMOVE,
    ZUG_FEN_ERR_INVARIANTS, /* parsed, but fails zug_position_is_valid */
    ZUG_FEN_ERR_LEGALITY    /* parsed structurally, but fails policy */
} ZugFenError;

/* Large enough for any canonical FEN zug_fen_format can produce: the
 * longest possible placement (71 characters) plus the five remaining
 * fields and separators at their maximum widths (104 characters total)
 * plus the terminating NUL. */
enum {
    ZUG_FEN_STRING_SIZE = 128
};

/* Parse a strict FEN string into *pos. On success returns true, fills
 * *pos completely (bitboards, mailbox, and scalar fields in
 * agreement), and stores ZUG_FEN_OK in *error if error is non-NULL.
 * On failure returns false, stores the first detected error category
 * in *error if error is non-NULL, and leaves *pos unspecified.
 *
 * pos must not be NULL (asserted). fen may be NULL (rejected with
 * ZUG_FEN_ERR_NULL_OR_EMPTY). error may be NULL. */
bool zug_fen_parse(const char *fen, ZugPosition *pos, ZugFenError *error);

/* Parse using the documented static external-input legality policy in
 * zug_position_is_legal. Structural parsing remains available through
 * zug_fen_parse. */
bool zug_fen_parse_legal(const char *fen, ZugPosition *pos, ZugFenError *error);

/* Short human-readable message for every defined error code; "?" for
 * unknown values. */
const char *zug_fen_error_string(ZugFenError error);

/* Render *pos as canonical FEN into buf (bounded, NUL-terminated):
 * placement from the mailbox (rank 8 first, empty runs collapsed to
 * digits), side as w/b, castling in KQkq order or '-', en passant
 * square name or '-', counters in decimal; single spaces between
 * fields, no trailing whitespace. Returns the number of characters
 * written excluding the terminating NUL, or -1 if pos or buf is NULL,
 * buf_size is too small, or the position is corrupted (for example a
 * mailbox entry outside the valid piece range); never crashes on
 * corrupted input. */
int zug_fen_format(const ZugPosition *pos, char *buf, size_t buf_size);

#ifdef __cplusplus
}
#endif

#endif
