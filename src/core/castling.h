#ifndef ZUG_CASTLING_H
#define ZUG_CASTLING_H

/*
 * Internal shared helper, NOT part of the public API under
 * include/zug/: the castling-feasibility rule shared by
 * src/core/move.c (zug_move_parse) and src/core/movegen.c
 * (zug_move_gen). It lives here so the two consumers cannot drift
 * apart.
 *
 * King safety (passing through or landing on an attacked square) is
 * deliberately NOT part of this rule; that lives in zug/legal.h
 * (castling_path_safe).
 */

#include <stdbool.h>

#include "zug/position.h"
#include "zug/types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* True if the pseudo-legal castling move from->to is feasible for
 * mover: the king on its home square, the matching right still set,
 * the mover's rook on the corner, and every square strictly between
 * king and rook empty (kingside: f- and g-file squares; queenside:
 * b-, c-, and d-file squares). to must be a two-square king move on
 * the g- or c-file (the caller checks geometry). */
bool zug_castling_available(const ZugPosition *pos, ZugColor mover,
                            ZugSquare from, ZugSquare to);

#ifdef __cplusplus
}
#endif

#endif
