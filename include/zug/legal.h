#ifndef ZUG_LEGAL_H
#define ZUG_LEGAL_H

/*
 * King-safety legality: the filter that turns the pseudo-legal move
 * set (zug_move_gen) into the legal move set.
 *
 * The canonical legality test is make-then-probe: make
 * the move (on a private copy), find the mover's king, and test
 * whether any enemy piece attacks its square afterwards. This
 * automatically handles pinned-piece moves, moves that walk into
 * check, king moves along an attacker's ray, and the en-passant
 * discovered-check case where the captured pawn and the capturing
 * pawn together vacate the square that blocked an enemy slider's ray.
 * Castling is the one special case: the king's start, pass-over, and
 * destination squares must all be unattacked by the enemy in the
 * PRE-move position (make moves the king two squares and would only
 * see the destination), and the rook's path is not checked.
 *
 * No dynamic allocation and no global mutable state: the legality
 * tests are pure functions of the position (and caller-supplied
 * buffers).
 */

#include <stdbool.h>
#include <stddef.h>

#include "zug/move.h"
#include "zug/movegen.h"
#include "zug/position.h"
#include "zug/types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* True if any piece of `by_color` attacks `square` in `pos`.
 *
 * Iterates pos->colors[by_color] via zug_bb_pop_lsb and tests
 * zug_attacks_piece(pos->mailbox[from], from, pos->occupancy) for
 * each, returning true on the first hit. pos must not be NULL
 * (asserted). O(piece-count), stateless, no allocation. */
bool zug_position_square_attacked(const ZugPosition *pos, ZugSquare square,
                                  ZugColor by_color);

/* Static external-input legality policy. The structural validator remains
 * separate and does not claim historical reachability. */
bool zug_position_is_legal(const ZugPosition *pos);

/* True if `move` is pseudo-legal in `pos` AND legal: it does not leave
 * the mover's king in check, and (for castling) the king does not pass
 * through or land on an attacked square.
 *
 * For non-castling moves: the move is applied to a private copy of
 * the position (saving a ZugUndo), the mover's king is located, the
 * copy is tested for an enemy attack on the king, and the copy is
 * discarded; the caller's position is unchanged. The exact post-move
 * occupancy is what catches pins, discovered checks, and the
 * en-passant-discovered-check case.
 *
 * For castling moves (kind CASTLING): the king's start, pass-over,
 * and destination squares must all be unattacked by the enemy in the
 * PRE-move position (kingside: e1/f1/g1 white, e8/f8/g8 black;
 * queenside: e1/d1/c1 white, e8/d8/c8 black). The rook's path is not
 * checked for attack (only the king's). This is checked before make
 * because make moves the king two squares and would only see the
 * destination.
 *
 * `move` must be a pseudo-legal move of pos->side_to_move
 * (caller-guaranteed; this function does not re-check geometry). pos
 * must not be NULL (asserted). */
bool zug_move_is_legal(const ZugPosition *pos, ZugMove move);

/* Generate all legal moves for pos->side_to_move into moves[0..max).
 * Returns the number written (capped at max). Equivalent to
 * zug_move_gen followed by filtering with zug_move_is_legal;
 * preserves zug_move_gen's deterministic order. max == 0 returns 0.
 * pos and moves must not be NULL (asserted). */
size_t zug_move_gen_legal(const ZugPosition *pos, ZugMove *moves, size_t max);

#ifdef __cplusplus
}
#endif

#endif
