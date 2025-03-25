#ifndef ZUG_HASH_H
#define ZUG_HASH_H

/*
 * Zobrist hashing of positions.
 *
 * A 64-bit Zobrist hash is the XOR of per-key random-looking values:
 * one key per (colored piece, square), one per castling-rights mask,
 * one per en-passant file, and one for the side to move. It is the
 * position identity used for transposition tables and repetition
 * detection: two positions hash identically iff (piece placement,
 * side to move, castling rights, en passant file) coincide. The
 * halfmove clock and fullmove number are deliberately NOT part of the
 * identity.
 *
 * Key derivation is pure, deterministic, and stateless: every key is
 * mix(BASE + index) for a category base constant and the key's index,
 * with a strong 64-bit finalizer. There is no global key table and no
 * initialization function — the same philosophy as zug/attacks.h.
 * Keys are non-zero and pairwise distinct (asserted by
 * tests), and identical on every run and on every compiler.
 *
 * The hash of a position is maintained incrementally: ZugPosition
 * carries a hash field that constructors set and make/unmake update
 * with XOR deltas. zug_position_hash is the from-scratch reference
 * implementation the incremental update is tested against; it is also
 * used by the constructors.
 */

#include <stdbool.h>
#include <stdint.h>

#include "zug/position.h"
#include "zug/types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Key derivation. Each key is a strong avalanche mix of a category
 * base constant combined with the key's indices, so no global table
 * or initialization is needed. All keys are non-zero and pairwise
 * distinct (asserted by tests). */
uint64_t zug_zobrist_piece(ZugPiece piece, ZugSquare square); /* 12*64 */
uint64_t zug_zobrist_castling(uint8_t rights);                /* 16    */
uint64_t zug_zobrist_en_passant(ZugFile file);                /* 8     */
uint64_t zug_zobrist_side_to_move(void);                      /* 1     */

/* Full Zobrist hash of pos, recomputed from scratch:
 *   XOR of zug_zobrist_piece(mailbox[sq], sq) over every occupied sq
 *   ^ zug_zobrist_castling(castling_rights)
 *   ^ (ep key, see zug_position_ep_key_active)
 *   ^ (side_to_move == ZUG_BLACK ? zug_zobrist_side_to_move() : 0)
 * This is the reference implementation the incremental update is
 * tested against. pos must not be NULL (asserted). */
uint64_t zug_position_hash(const ZugPosition *pos);

/* The FIDE en-passant rule: true if
 * pos's en-passant square is set AND at least one en-passant capture
 * is legal in pos (full king-safety legality — the en-passant
 * discovered-check case, where the capture vacates both pawns'
 * squares and exposes the capturer's king, is illegal). The en-passant
 * Zobrist key participates in a position's hash if and only if this
 * function returns true; zug_position_hash and zug_position_make
 * apply the rule identically. pos must not be NULL (asserted). */
bool zug_position_ep_key_active(const ZugPosition *pos);

#ifdef __cplusplus
}
#endif

#endif
