#ifndef ZUG_POSITION_H
#define ZUG_POSITION_H

/*
 * Chess position representation.
 *
 * Hybrid model: per-piece-type and per-color bitboards plus a 64-square
 * mailbox, kept in agreement. Invariants for a valid position:
 *
 *   - pieces[type] has a bit exactly at each square whose mailbox entry
 *     is a piece of that type;
 *   - colors[color] is the union of that color's piece bits;
 *   - occupancy is colors[ZUG_WHITE] | colors[ZUG_BLACK];
 *   - the two color sets are disjoint;
 *   - exactly one king per color;
 *   - no pawns on rank 1 or rank 8;
 *   - side_to_move is ZUG_WHITE or ZUG_BLACK;
 *   - en_passant_square is ZUG_SQUARE_NONE or a square on rank 3 or 6;
 *   - castling_rights uses only the four defined bits;
 *   - halfmove_clock >= 0 and fullmove_number >= 1.
 *
 * The `hash` field holds the position's Zobrist hash (see zug/hash.h):
 * the constructors (zug_position_startpos, zug_fen_parse) set it from
 * zug_position_hash, and make/unmake maintain it incrementally, so it
 * is always the position's current identity. It is a maintained field,
 * not an invariant of the board data; zug_position_is_valid does not
 * check it.
 *
 * No dynamic allocation: all storage is fixed.
 */

#include <stdbool.h>
#include <stdint.h>

#include "zug/bitboard.h"
#include "zug/types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Castling-rights bitmask (FEN letter order: K Q k q). */
enum {
    ZUG_CASTLING_WHITE_KINGSIDE = 1 << 0,  /* K */
    ZUG_CASTLING_WHITE_QUEENSIDE = 1 << 1, /* Q */
    ZUG_CASTLING_BLACK_KINGSIDE = 1 << 2,  /* k */
    ZUG_CASTLING_BLACK_QUEENSIDE = 1 << 3, /* q */
    ZUG_CASTLING_ALL = 0x0F
};

typedef struct ZugPosition {
    ZugBitboard pieces[ZUG_PIECE_TYPE_COUNT]; /* by piece type */
    ZugBitboard colors[ZUG_COLOR_COUNT];      /* by color */
    ZugBitboard occupancy;                    /* colors[0] | colors[1] */
    ZugPiece mailbox[ZUG_SQUARE_COUNT];       /* piece per square or
                                               * ZUG_PIECE_NONE */
    ZugColor side_to_move;
    uint8_t castling_rights;     /* ZUG_CASTLING_* mask */
    ZugSquare en_passant_square; /* ZUG_SQUARE_NONE if none */
    int halfmove_clock;          /* since pawn move/capture */
    int fullmove_number;         /* starts at 1 */
    uint64_t hash;               /* Zobrist hash, maintained by
                                  * constructors and make/unmake */
} ZugPosition;

/* Reset pos to the standard starting position: white to move, all four
 * castling rights, no en passant, halfmove clock 0, fullmove number 1. */
void zug_position_startpos(ZugPosition *pos);

/* Internal-consistency check (not full chess legality). Returns false
 * on any invariant violation listed above; never asserts. */
bool zug_position_is_valid(const ZugPosition *pos);

/* Static external-input legality policy. This preserves the structural
 * meaning of zug_position_is_valid and additionally rejects adjacent kings,
 * both kings in check, impossible side-to-move check configurations,
 * castling rights without their king/rook, and inconsistent en passant. It
 * does not claim historical reachability. */
bool zug_position_is_legal(const ZugPosition *pos);

#ifdef __cplusplus
}
#endif

#endif
