#include "zug/hash.h"

#include <assert.h>
#include <stddef.h>
#include <stdint.h>

#include "zug/attacks.h"
#include "zug/bitboard.h"
#include "zug/position.h"
#include "zug/types.h"

/* MurmurHash3-style 64-bit finalizer: a bijection on uint64_t (each
 * xorshift is invertible and each multiplication by an odd constant
 * is invertible modulo 2^64), so distinct inputs produce distinct
 * keys. */
static uint64_t mix(uint64_t x)
{
    x ^= x >> 33;
    x *= 0xff51afd7ed558ccdULL;
    x ^= x >> 33;
    x *= 0xc4ceb9fe1a85ec53ULL;
    x ^= x >> 33;
    return x;
}

/* Category base constants: disjoint value ranges (piece indices span
 * 0..767, castling 0..15, en passant 0..7, side 0), so the mixed
 * inputs are pairwise distinct and categories cannot collide. */
static const uint64_t ZOBRIST_PIECE_BASE = 0x9E3779B97F4A7C15ULL;
static const uint64_t ZOBRIST_CASTLING_BASE = 0xC2B2AE3D27D4EB4FULL;
static const uint64_t ZOBRIST_EN_PASSANT_BASE = 0x165667B19E3779F9ULL;
static const uint64_t ZOBRIST_SIDE_BASE = 0x27D4EB2F165667C5ULL;

uint64_t zug_zobrist_piece(ZugPiece piece, ZugSquare square)
{
    assert(piece >= ZUG_WHITE_PAWN && piece < ZUG_PIECE_COUNT);
    assert(zug_square_is_valid((int)square));

    return mix(ZOBRIST_PIECE_BASE +
               (uint64_t)((int)piece * ZUG_SQUARE_COUNT + (int)square));
}

uint64_t zug_zobrist_castling(uint8_t rights)
{
    return mix(ZOBRIST_CASTLING_BASE + (uint64_t)rights);
}

uint64_t zug_zobrist_en_passant(ZugFile file)
{
    assert(file >= ZUG_FILE_A && file < ZUG_FILE_COUNT);

    return mix(ZOBRIST_EN_PASSANT_BASE + (uint64_t)file);
}

uint64_t zug_zobrist_side_to_move(void)
{
    return mix(ZOBRIST_SIDE_BASE);
}

bool zug_position_ep_key_active(const ZugPosition *pos)
{
    ZugSquare ep;
    int capturer_rank;
    int step;

    assert(pos != NULL);

    ep = pos->en_passant_square;
    if (ep == ZUG_SQUARE_NONE) {
        return false;
    }

    /* The capturer stands on an adjacent file, one rank toward its own
     * side: black (moving down) on rank(ep)+1, white on rank(ep)-1.
     * Constructors guarantee the ep square is on rank 3 or 6, so the
     * capturer's rank is always in bounds; the guard is defensive. */
    step = (pos->side_to_move == ZUG_BLACK) ? 1 : -1;
    capturer_rank = (int)zug_square_rank(ep) + step;
    if (capturer_rank < ZUG_RANK_1 || capturer_rank >= ZUG_RANK_COUNT) {
        return false;
    }

    for (int df = -1; df <= 1; df += 2) {
        int capturer_file = (int)zug_square_file(ep) + df;
        ZugSquare from;
        ZugSquare victim_square;
        ZugSquare king_square;
        ZugColor foe;
        ZugBitboard occupancy_after;
        ZugBitboard attackers;
        bool attacked;

        if (capturer_file < ZUG_FILE_A || capturer_file >= ZUG_FILE_COUNT) {
            continue;
        }
        from = zug_square_make((ZugFile)capturer_file, (ZugRank)capturer_rank);
        if (pos->mailbox[from] != zug_piece_make(pos->side_to_move, ZUG_PAWN)) {
            continue;
        }

        /* King-safety probe on the capture's post-move occupancy: the
         * capturer leaves `from`, the double-pushed victim leaves the
         * square beyond `ep` (toward the victim's own side), and the
         * capturer lands on `ep`. The occupancy transition is exactly
         * what zug_position_make would produce, so this probe has the
         * same semantics as make-then-probe (zug_move_is_legal) — the
         * discovered-check case vacates both pawns and is caught by
         * the changed slider rays. A make-based probe cannot be used:
         * make itself calls this predicate. */
        victim_square = (ZugSquare)((int)ep + step * (int)ZUG_FILE_COUNT);
        occupancy_after = pos->occupancy ^ zug_bb_square(from) ^
                          zug_bb_square(victim_square) ^ zug_bb_square(ep);

        foe = (ZugColor)(pos->side_to_move ^ 1);
        king_square =
            zug_bb_lsb(pos->pieces[ZUG_KING] & pos->colors[pos->side_to_move]);

        /* The victim pawn is the only enemy piece the capture removes;
         * the capturer's own pawn and the vacated squares are
         * represented by occupancy_after. */
        attackers = pos->colors[foe] & ~zug_bb_square(victim_square);
        attacked = false;
        while (attackers != 0) {
            ZugSquare from_sq = zug_bb_pop_lsb(&attackers);

            if (zug_bb_test(zug_attacks_piece(pos->mailbox[from_sq], from_sq,
                                              occupancy_after),
                            king_square)) {
                attacked = true;
                break;
            }
        }
        if (!attacked) {
            return true;
        }
    }
    return false;
}

uint64_t zug_position_hash(const ZugPosition *pos)
{
    uint64_t hash;

    assert(pos != NULL);

    hash = 0;
    for (int square = 0; square < ZUG_SQUARE_COUNT; ++square) {
        ZugPiece piece = pos->mailbox[square];

        if (piece != ZUG_PIECE_NONE) {
            hash ^= zug_zobrist_piece(piece, (ZugSquare)square);
        }
    }
    hash ^= zug_zobrist_castling(pos->castling_rights);
    if (zug_position_ep_key_active(pos)) {
        hash ^= zug_zobrist_en_passant(zug_square_file(pos->en_passant_square));
    }
    if (pos->side_to_move == ZUG_BLACK) {
        hash ^= zug_zobrist_side_to_move();
    }
    return hash;
}
