#include "zug/movegen.h"

#include <assert.h>
#include <stdbool.h>

#include "castling.h"
#include "zug/attacks.h"
#include "zug/bitboard.h"
#include "zug/position.h"
#include "zug/types.h"

/* Promotion pieces in the documented generation order (n, b, r, q). */
static const ZugPieceType PROMOTION_PIECES[4] = {
    ZUG_KNIGHT,
    ZUG_BISHOP,
    ZUG_ROOK,
    ZUG_QUEEN,
};

/* Largest number of moves one piece can generate from a single square:
 * a pawn promoting on both capture diagonals (4 + 4 + 4 = 12) or a king
 * with both castling moves (8 + 2 = 10). */
enum {
    ZUG_PER_PIECE_MAX = 16
};

/* Write one move; the count stops at max, so zug_move_gen's return is
 * the number of moves written (capped at max). */
static void emit_move(ZugMove *moves, size_t max, size_t *count, ZugMove move)
{
    if (*count < max) {
        moves[*count] = move;
        ++*count;
    }
}

/* Stable insertion sort by to square ascending (moves sharing a to
 * square keep their relative order, preserving the n, b, r, q promotion
 * order). */
static void sort_by_to(ZugMove *moves, size_t count)
{
    for (size_t i = 1; i < count; ++i) {
        ZugMove move = moves[i];
        size_t j = i;

        while (j > 0 &&
               (int)zug_move_to(moves[j - 1]) > (int)zug_move_to(move)) {
            moves[j] = moves[j - 1];
            --j;
        }
        moves[j] = move;
    }
}

/* All moves of one pawn: pushes (single, double, promotion) and captures
 * (quiet, promotion, en passant), ordered by to square ascending. */
static void gen_pawn_moves(const ZugPosition *pos, ZugColor mover,
                           ZugBitboard foe, ZugSquare from, ZugMove *moves,
                           size_t max, size_t *count)
{
    int direction = (mover == ZUG_WHITE) ? 1 : -1;
    ZugRank home_rank = (mover == ZUG_WHITE) ? ZUG_RANK_2 : ZUG_RANK_7;
    ZugRank last_rank = (mover == ZUG_WHITE) ? ZUG_RANK_8 : ZUG_RANK_1;
    ZugMove candidates[ZUG_PER_PIECE_MAX];
    size_t n = 0;
    ZugSquare push_one =
        (ZugSquare)((int)from + direction * (int)ZUG_FILE_COUNT);
    bool push_one_empty;

    push_one_empty = zug_square_is_valid((int)push_one) &&
                     pos->mailbox[push_one] == ZUG_PIECE_NONE;

    if (push_one_empty) {
        if (zug_square_rank(push_one) == last_rank) {
            for (size_t p = 0; p < 4; ++p) {
                candidates[n++] =
                    zug_move_make(from, push_one, ZUG_MOVE_KIND_PROMOTION,
                                  PROMOTION_PIECES[p]);
            }
        } else {
            candidates[n++] = zug_move_make(from, push_one, ZUG_MOVE_KIND_QUIET,
                                            ZUG_PIECE_TYPE_NONE);
        }
        if (zug_square_rank(from) == home_rank) {
            ZugSquare push_two =
                (ZugSquare)((int)from + 2 * direction * (int)ZUG_FILE_COUNT);

            if (zug_square_is_valid((int)push_two) &&
                pos->mailbox[push_two] == ZUG_PIECE_NONE) {
                candidates[n++] =
                    zug_move_make(from, push_two, ZUG_MOVE_KIND_DOUBLE_PUSH,
                                  ZUG_PIECE_TYPE_NONE);
            }
        }
    }

    {
        ZugBitboard targets = zug_attacks_pawn(mover, from);

        while (targets != 0) {
            ZugSquare to = zug_bb_pop_lsb(&targets);

            if (to == pos->en_passant_square) {
                candidates[n++] = zug_move_make(
                    from, to, ZUG_MOVE_KIND_EN_PASSANT, ZUG_PIECE_TYPE_NONE);
            } else if (zug_bb_test(foe, to)) {
                if (zug_square_rank(to) == last_rank) {
                    for (size_t p = 0; p < 4; ++p) {
                        candidates[n++] =
                            zug_move_make(from, to, ZUG_MOVE_KIND_PROMOTION,
                                          PROMOTION_PIECES[p]);
                    }
                } else {
                    candidates[n++] = zug_move_make(
                        from, to, ZUG_MOVE_KIND_QUIET, ZUG_PIECE_TYPE_NONE);
                }
            }
        }
    }

    sort_by_to(candidates, n);
    for (size_t i = 0; i < n; ++i) {
        emit_move(moves, max, count, candidates[i]);
    }
}

/* Moves of one piece whose targets are exactly a square set: every
 * target square in ascending order (pop_lsb order), filtered to
 * non-own squares. */
static void gen_target_moves(ZugSquare from, ZugBitboard targets,
                             ZugBitboard own, ZugMove *moves, size_t max,
                             size_t *count)
{
    while (targets != 0) {
        ZugSquare to = zug_bb_pop_lsb(&targets);

        if (!zug_bb_test(own, to)) {
            emit_move(moves, max, count,
                      zug_move_make(from, to, ZUG_MOVE_KIND_QUIET,
                                    ZUG_PIECE_TYPE_NONE));
        }
    }
}

/* Castling feasibility lives in src/core/castling.c (shared with
 * src/core/move.c; see castling.h). King safety (passing through or
 * landing on an attacked square) is deliberately not checked here,
 * matching zug_move_parse; the generator/parser agreement tests keep
 * the two consumers in lockstep. */

/* All moves of one king: quiet one-square moves plus both castling
 * moves, ordered by to square ascending (so e1c1 precedes e1g1). */
static void gen_king_moves(const ZugPosition *pos, ZugColor mover,
                           ZugBitboard own, ZugSquare from, ZugMove *moves,
                           size_t max, size_t *count)
{
    ZugMove candidates[ZUG_PER_PIECE_MAX];
    size_t n = 0;
    ZugBitboard targets = zug_attacks_king(from);

    while (targets != 0) {
        ZugSquare to = zug_bb_pop_lsb(&targets);

        if (!zug_bb_test(own, to)) {
            candidates[n++] = zug_move_make(from, to, ZUG_MOVE_KIND_QUIET,
                                            ZUG_PIECE_TYPE_NONE);
        }
    }

    {
        ZugSquare queenside =
            (mover == ZUG_WHITE) ? ZUG_SQUARE_C1 : ZUG_SQUARE_C8;
        ZugSquare kingside =
            (mover == ZUG_WHITE) ? ZUG_SQUARE_G1 : ZUG_SQUARE_G8;

        if (zug_castling_available(pos, mover, from, queenside)) {
            candidates[n++] = zug_move_make(
                from, queenside, ZUG_MOVE_KIND_CASTLING, ZUG_PIECE_TYPE_NONE);
        }
        if (zug_castling_available(pos, mover, from, kingside)) {
            candidates[n++] = zug_move_make(
                from, kingside, ZUG_MOVE_KIND_CASTLING, ZUG_PIECE_TYPE_NONE);
        }
    }

    sort_by_to(candidates, n);
    for (size_t i = 0; i < n; ++i) {
        emit_move(moves, max, count, candidates[i]);
    }
}

size_t zug_move_gen(const ZugPosition *pos, ZugMove *moves, size_t max)
{
    ZugColor mover;
    ZugBitboard own;
    ZugBitboard foe;
    size_t count = 0;

    assert(pos != NULL);
    assert(moves != NULL);

    if (max == 0) {
        return 0;
    }

    mover = pos->side_to_move;
    own = pos->colors[mover];
    foe = pos->colors[mover ^ 1];

    {
        ZugBitboard pawns = pos->pieces[ZUG_PAWN] & own;

        while (pawns != 0) {
            ZugSquare from = zug_bb_pop_lsb(&pawns);

            gen_pawn_moves(pos, mover, foe, from, moves, max, &count);
        }
    }

    {
        ZugBitboard knights = pos->pieces[ZUG_KNIGHT] & own;

        while (knights != 0) {
            ZugSquare from = zug_bb_pop_lsb(&knights);

            gen_target_moves(from, zug_attacks_knight(from), own, moves, max,
                             &count);
        }
    }

    {
        ZugBitboard bishops = pos->pieces[ZUG_BISHOP] & own;

        while (bishops != 0) {
            ZugSquare from = zug_bb_pop_lsb(&bishops);

            gen_target_moves(from, zug_attacks_bishop(from, pos->occupancy),
                             own, moves, max, &count);
        }
    }

    {
        ZugBitboard rooks = pos->pieces[ZUG_ROOK] & own;

        while (rooks != 0) {
            ZugSquare from = zug_bb_pop_lsb(&rooks);

            gen_target_moves(from, zug_attacks_rook(from, pos->occupancy), own,
                             moves, max, &count);
        }
    }

    {
        ZugBitboard queens = pos->pieces[ZUG_QUEEN] & own;

        while (queens != 0) {
            ZugSquare from = zug_bb_pop_lsb(&queens);

            gen_target_moves(from, zug_attacks_queen(from, pos->occupancy), own,
                             moves, max, &count);
        }
    }

    {
        ZugBitboard kings = pos->pieces[ZUG_KING] & own;
        ZugSquare from = zug_bb_lsb(kings);

        assert(from != ZUG_SQUARE_NONE); /* valid positions hold a king */
        gen_king_moves(pos, mover, own, from, moves, max, &count);
    }

    return count;
}
