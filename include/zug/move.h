#ifndef ZUG_MOVE_H
#define ZUG_MOVE_H

/*
 * Compact move representation, UCI move parsing, and make/unmake.
 *
 * ZugMove is a 32-bit word with the fixed encoding below:
 *
 *     bits  0..5   from square (0..63)
 *     bits  6..11  to square (0..63)
 *     bits 12..14  ZugMoveKind
 *     bits 15..16  promotion piece code: piece_type - ZUG_KNIGHT
 *                  (0 = knight, 1 = bishop, 2 = rook, 3 = queen);
 *                  meaningful only when kind is ZUG_MOVE_KIND_PROMOTION
 *
 * Captures are not a separate kind: a QUIET or PROMOTION move is a
 * capture iff the destination square is occupied (en passant is the
 * one kind whose capture target is not the destination square). This
 * keeps the encoding minimal; the position, not the move, carries
 * capture information. Castling is encoded as the king's two-square
 * move (UCI convention, e.g. "e1g1"); make/unmake derive the rook's
 * motion from the king's destination.
 *
 * ZUG_MOVE_NONE is zero. A quiet a1-to-a1 move can never occur, so
 * zero is a safe sentinel and zug_move_is_none detects it.
 *
 * zug_move_parse accepts UCI long algebraic notation ("e2e4",
 * "e7e8q") and validates pseudo-legality in the context of a position:
 * mover ownership, no self-capture, piece geometry, promotion rules,
 * castling rights/rook/path, en passant. King safety is out of scope:
 * a move that leaves the mover's king in check, or castles through
 * check, still parses. Full legality arrives with move generation.
 *
 * No dynamic allocation and no global mutable state anywhere in this
 * interface; make/unmake are pure with respect to everything except
 * the ZugPosition (and caller-supplied ZugUndo record) they operate
 * on.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "zug/position.h"
#include "zug/types.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef uint32_t ZugMove;

typedef enum {
    ZUG_MOVE_KIND_QUIET = 0,   /* ordinary move; it is a capture iff the
                                * destination square is occupied */
    ZUG_MOVE_KIND_DOUBLE_PUSH, /* pawn two-square advance */
    ZUG_MOVE_KIND_EN_PASSANT,  /* pawn captures the en passant pawn */
    ZUG_MOVE_KIND_CASTLING,    /* king moves two squares toward the rook */
    ZUG_MOVE_KIND_PROMOTION,   /* pawn reaches the last rank */
    ZUG_MOVE_KIND_COUNT
} ZugMoveKind;

/* Sentinel "no move": zero, which cannot be a real move (a quiet
 * a1-to-a1 move never occurs). */
#define ZUG_MOVE_NONE ((ZugMove)0)

/* Constructor: asserts from/to valid, from != to, kind valid, and
 * that promotion is a knight/bishop/rook/queen iff kind is PROMOTION
 * (and ZUG_PIECE_TYPE_NONE otherwise). */
ZugMove zug_move_make(ZugSquare from, ZugSquare to, ZugMoveKind kind,
                      ZugPieceType promotion);

ZugSquare zug_move_from(ZugMove move);
ZugSquare zug_move_to(ZugMove move);
ZugMoveKind zug_move_kind(ZugMove move);

/* ZUG_PIECE_TYPE_NONE unless kind is PROMOTION. */
ZugPieceType zug_move_promotion(ZugMove move);

bool zug_move_is_none(ZugMove move);

/* EN_PASSANT is always a capture; otherwise a capture iff the
 * destination square is occupied in pos. pos must not be NULL
 * (asserted). */
bool zug_move_is_capture(const ZugPosition *pos, ZugMove move);

/* UCI-style long algebraic name: "e2e4", "e7e8q". Bounded,
 * NUL-terminated; returns the written length excluding the NUL, or -1
 * if buf is NULL, buf_size is too small, or the move carries invalid
 * kind or promotion bits (never crashes on garbage input). */
enum {
    ZUG_MOVE_NAME_SIZE = 6
}; /* "e7e8q" plus NUL */
int zug_move_name(ZugMove move, char *buf, size_t buf_size);

typedef enum {
    ZUG_MOVE_PARSE_OK = 0,
    ZUG_MOVE_PARSE_ERR_SYNTAX, /* malformed string; detectable from the
                                * string alone, no position needed */
    ZUG_MOVE_PARSE_ERR_ILLEGAL /* well-formed, but not applicable to
                                * this position */
} ZugMoveParseError;

/* Parse a UCI move string in the context of pos. On success returns
 * true, fills *move completely (kind derived, promotion set) and
 * ready for zug_position_make, and stores ZUG_MOVE_PARSE_OK in *error
 * if error is non-NULL. On failure returns false, stores the first
 * detected category in *error if error is non-NULL, and leaves *move
 * unspecified.
 *
 * Syntax errors (string alone): length other than 4 or 5; unparseable
 * square names; from == to; a fifth character other than n/b/r/q.
 * Everything else is an illegal move in pos: no mover piece on from,
 * self-capture, promotion rules, piece geometry, castling rules.
 * King safety is NOT checked (see the header comment).
 *
 * pos and move must not be NULL (asserted); text may be NULL (rejected
 * as a syntax error). */
bool zug_move_parse(const char *text, const ZugPosition *pos, ZugMove *move,
                    ZugMoveParseError *error);

/* Undo record filled by zug_position_make and consumed by
 * zug_position_unmake. Side to move and fullmove number are not stored
 * because they are deterministic from the mover's color; the pre-move
 * Zobrist hash is stored so unmake can restore it exactly. */
typedef struct ZugUndo {
    ZugPiece captured;           /* ZUG_PIECE_NONE if nothing captured;
                                  * for EN_PASSANT this is the captured
                                  * pawn */
    uint8_t castling_rights;     /* before the move */
    ZugSquare en_passant_square; /* before the move */
    int halfmove_clock;          /* before the move */
    uint64_t hash;               /* Zobrist hash before the move */
} ZugUndo;

/* Apply move to pos. mover is pos->side_to_move before the call.
 *
 * Asserts the internal invariants: pos/undo non-NULL; move !=
 * ZUG_MOVE_NONE; kind valid; from != to; promotion piece valid iff
 * kind is PROMOTION; the mailbox holds a piece of the mover on from;
 * kind matches the piece type (DOUBLE_PUSH, EN_PASSANT, PROMOTION
 * only for pawns; CASTLING only for the king); PROMOTION destinations
 * are on the mover's last rank; DOUBLE_PUSH stays on the file and
 * moves exactly two ranks; EN_PASSANT targets exactly
 * pos->en_passant_square. make() does NOT re-validate castling
 * rights, rook presence, or path emptiness: callers (zug_move_parse,
 * move generation) guarantee those.
 *
 * *undo receives the captured piece (or ZUG_PIECE_NONE), castling
 * rights, en passant square, halfmove clock, and Zobrist hash as they
 * were before the move. After the call the side to move is flipped,
 * the fullmove number is incremented if the mover is black, every
 * board field (mailbox, bitboards, occupancy) is in agreement, and
 * the position's hash has been updated incrementally to match the new
 * position (see zug/hash.h). */
void zug_position_make(ZugPosition *pos, ZugMove move, ZugUndo *undo);

/* Exact inverse of zug_position_make, in reverse order. mover is the
 * opposite of pos->side_to_move before the call. Asserts pos/undo
 * non-NULL, the move's structural invariants (as in make), and that
 * the mailbox holds a piece of the mover on the move's to square.
 * Restores the mover's piece to the from square (a pawn for
 * PROMOTION), the rook to its corner for CASTLING, the captured piece
 * for captures / en passant / promotion captures, and the castling
 * rights, en passant square, halfmove clock, and Zobrist hash from
 * *undo.
 *
 * After a make/unmake pair the position is field-for-field identical
 * to the original. */
void zug_position_unmake(ZugPosition *pos, ZugMove move, const ZugUndo *undo);

#ifdef __cplusplus
}
#endif

#endif
