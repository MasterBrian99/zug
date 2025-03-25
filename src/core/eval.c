#include "zug/eval.h"

#include <assert.h>
#include <stddef.h>

#include "zug/attacks.h"
#include "zug/bitboard.h"
#include "zug/types.h"

/* Classical material values in centipawns (kings contribute 0: both
 * sides always have exactly one, and king placement is handled by the
 * king piece-square table). */
static const int32_t PIECE_VALUES[ZUG_PIECE_TYPE_COUNT] = {
    100, /* ZUG_PAWN */
    320, /* ZUG_KNIGHT */
    330, /* ZUG_BISHOP */
    500, /* ZUG_ROOK */
    900, /* ZUG_QUEEN */
    0,   /* ZUG_KING */
};

/* Structural term constants. */
enum {
    DOUBLED_PENALTY = 50,   /* per pawn beyond the first on a file */
    ISOLATED_PENALTY = 50,  /* per pawn with no friendly adjacent-file
                             * pawns */
    PASSED_BONUS = 50,      /* per pawn with no enemy pawn ahead on its
                             * file or adjacent files */
    BISHOP_PAIR_BONUS = 50, /* per side with at least two bishops */
    TEMPO_BONUS = 10,
    MOBILITY_BONUS = 2,
    KING_SAFETY_PENALTY = 5,
    PAWN_SHIELD_BONUS = 8,
    PASSED_RANK_BONUS = 10,
    ROOK_OPEN_FILE_BONUS = 20,
    ROOK_SEMIOPEN_FILE_BONUS = 10,
    ENDGAME_KING_BONUS = 12,
    PHASE_MAX = 24
};

/* Piece-square tables from White's perspective, indexed by Zug square
 * (0 = a1 .. 63 = h8, rank 1 row first). Transcribed exactly from the
 * "Simplified Evaluation Function" tables (Thomas Zipproth), as
 * reproduced on the Chess Programming Wiki, which list rank 8 first;
 * the row order is flipped here to match the square mapping. A Black
 * piece on square s indexes the table at (s ^ 56) — the vertical
 * mirror — so Black's bonuses are the mirror image of White's. */
static const int32_t PAWN_PST[ZUG_SQUARE_COUNT] = {
    /* clang-format off */
    /* rank 1 */   0,  0,  0,  0,  0,  0,  0,  0,
    /* rank 2 */   5, 10, 10, -20, -20, 10, 10,  5,
    /* rank 3 */   5, -5, -10,  0,  0, -10, -5,  5,
    /* rank 4 */   0,  0,  0, 20, 20,  0,  0,  0,
    /* rank 5 */   5,  5, 10, 25, 25, 10,  5,  5,
    /* rank 6 */  10, 10, 20, 30, 30, 20, 10, 10,
    /* rank 7 */  50, 50, 50, 50, 50, 50, 50, 50,
    /* rank 8 */   0,  0,  0,  0,  0,  0,  0,  0
    /* clang-format on */
};

static const int32_t KNIGHT_PST[ZUG_SQUARE_COUNT] = {
    /* clang-format off */
    /* rank 1 */ -50, -40, -30, -30, -30, -30, -40, -50,
    /* rank 2 */ -40, -20,  0,  5,  5,  0, -20, -40,
    /* rank 3 */ -30,  5,  10, 15, 15, 10,  5, -30,
    /* rank 4 */ -30,  0,  15, 20, 20, 15,  0, -30,
    /* rank 5 */ -30,  5,  15, 20, 20, 15,  5, -30,
    /* rank 6 */ -30,  0,  10, 15, 15, 10,  0, -30,
    /* rank 7 */ -40, -20,  0,  0,  0,  0, -20, -40,
    /* rank 8 */ -50, -40, -30, -30, -30, -30, -40, -50
    /* clang-format on */
};

static const int32_t BISHOP_PST[ZUG_SQUARE_COUNT] = {
    /* clang-format off */
    /* rank 1 */ -20, -10, -10, -10, -10, -10, -10, -20,
    /* rank 2 */ -10,  5,  0,  0,  0,  0,  5, -10,
    /* rank 3 */ -10,  10, 10, 10, 10, 10, 10, -10,
    /* rank 4 */ -10,  0,  10, 10, 10, 10,  0, -10,
    /* rank 5 */ -10,  5,  5,  10, 10,  5,  5, -10,
    /* rank 6 */ -10,  0,  5,  10, 10,  5,  0, -10,
    /* rank 7 */ -10,  0,  0,  0,  0,  0,  0, -10,
    /* rank 8 */ -20, -10, -10, -10, -10, -10, -10, -20
    /* clang-format on */
};

static const int32_t ROOK_PST[ZUG_SQUARE_COUNT] = {
    /* clang-format off */
    /* rank 1 */  0,  0,  0,  5,  5,  0,  0,  0,
    /* rank 2 */ -5,  0,  0,  0,  0,  0,  0, -5,
    /* rank 3 */ -5,  0,  0,  0,  0,  0,  0, -5,
    /* rank 4 */ -5,  0,  0,  0,  0,  0,  0, -5,
    /* rank 5 */ -5,  0,  0,  0,  0,  0,  0, -5,
    /* rank 6 */ -5,  0,  0,  0,  0,  0,  0, -5,
    /* rank 7 */  5, 10, 10, 10, 10, 10, 10,  5,
    /* rank 8 */  0,  0,  0,  0,  0,  0,  0,  0
    /* clang-format on */
};

static const int32_t QUEEN_PST[ZUG_SQUARE_COUNT] = {
    /* clang-format off */
    /* rank 1 */ -20, -10, -10, -5, -5, -10, -10, -20,
    /* rank 2 */ -10,  0,  5,  0,  0,  0,  0, -10,
    /* rank 3 */ -10,  5,  5,  5,  5,  5,  0, -10,
    /* rank 4 */  0,  0,  5,  5,  5,  5,  0, -5,
    /* rank 5 */ -5,  0,  5,  5,  5,  5,  0, -5,
    /* rank 6 */ -10,  5,  5,  5,  5,  5,  0, -10,
    /* rank 7 */ -10,  0,  0,  0,  0,  0,  0, -10,
    /* rank 8 */ -20, -10, -10, -5, -5, -10, -10, -20
    /* clang-format on */
};

static const int32_t KING_PST[ZUG_SQUARE_COUNT] = {
    /* clang-format off */
    /* rank 1 */  20, 30, 10,  0,  0, 10, 30, 20,
    /* rank 2 */  20, 20,  0,  0,  0,  0, 20, 20,
    /* rank 3 */ -10, -20, -20, -20, -20, -20, -20, -10,
    /* rank 4 */ -20, -30, -30, -40, -40, -30, -30, -20,
    /* rank 5 */ -30, -40, -40, -50, -50, -40, -40, -30,
    /* rank 6 */ -30, -40, -40, -50, -50, -40, -40, -30,
    /* rank 7 */ -30, -40, -40, -50, -50, -40, -40, -30,
    /* rank 8 */ -30, -40, -40, -50, -50, -40, -40, -30
    /* clang-format on */
};

static const int32_t *const PST_TABLES[ZUG_PIECE_TYPE_COUNT] = {
    PAWN_PST,   /* ZUG_PAWN */
    KNIGHT_PST, /* ZUG_KNIGHT */
    BISHOP_PST, /* ZUG_BISHOP */
    ROOK_PST,   /* ZUG_ROOK */
    QUEEN_PST,  /* ZUG_QUEEN */
    KING_PST    /* ZUG_KING */
};

/* Sum of the piece values of one color's pieces (kings count 0). */
static int32_t material_score(const ZugPosition *pos, ZugColor color)
{
    int32_t total = 0;

    for (int type = ZUG_PAWN; type < ZUG_PIECE_TYPE_COUNT; ++type) {
        total += PIECE_VALUES[type] *
                 zug_bb_popcount(pos->pieces[type] & pos->colors[color]);
    }
    return total;
}

/* Piece-square table sum for one color. White pieces index the table
 * by their square; Black pieces index the vertical mirror (s ^ 56). */
static int32_t piece_square_score(const ZugPosition *pos, ZugColor color)
{
    int32_t total = 0;

    for (int type = ZUG_PAWN; type < ZUG_PIECE_TYPE_COUNT; ++type) {
        const int32_t *table = PST_TABLES[type];
        ZugBitboard bb = pos->pieces[type] & pos->colors[color];

        while (bb != 0) {
            ZugSquare square = zug_bb_pop_lsb(&bb);
            int index = (int)square;

            if (color == ZUG_BLACK) {
                index ^= 56;
            }
            total += table[index];
        }
    }
    return total;
}

/* Negated doubled-pawn penalty for one color: DOUBLED_PENALTY per
 * pawn beyond the first on each file. */
static int32_t doubled_pawn_score(const ZugPosition *pos, ZugColor color)
{
    ZugBitboard pawns = pos->pieces[ZUG_PAWN] & pos->colors[color];
    int32_t penalty = 0;

    for (int file = ZUG_FILE_A; file < ZUG_FILE_COUNT; ++file) {
        int count = zug_bb_popcount(pawns & zug_bb_file_mask((ZugFile)file));

        if (count >= 2) {
            penalty += DOUBLED_PENALTY * (count - 1);
        }
    }
    return -penalty;
}

/* Negated isolated-pawn penalty for one color: ISOLATED_PENALTY per
 * pawn with no friendly pawns on either adjacent file (edge files
 * have one adjacent file). */
static int32_t isolated_pawn_score(const ZugPosition *pos, ZugColor color)
{
    ZugBitboard pawns = pos->pieces[ZUG_PAWN] & pos->colors[color];
    ZugBitboard bb = pawns;
    int32_t penalty = 0;

    while (bb != 0) {
        ZugSquare square = zug_bb_pop_lsb(&bb);
        int file = (int)zug_square_file(square);
        ZugBitboard neighbor_files = 0;

        if (file > ZUG_FILE_A) {
            neighbor_files |= zug_bb_file_mask((ZugFile)(file - 1));
        }
        if (file < ZUG_FILE_H) {
            neighbor_files |= zug_bb_file_mask((ZugFile)(file + 1));
        }
        if ((pawns & neighbor_files) == 0) {
            penalty += ISOLATED_PENALTY;
        }
    }
    return -penalty;
}

/* Mask of the squares strictly ahead of square on the same and both
 * adjacent files: toward rank 8 for White, toward rank 1 for Black.
 * Pawns never stand on the last rank, so the shifts are at most 56. */
static ZugBitboard passed_ahead_mask(ZugSquare square, ZugColor color)
{
    int rank = (int)zug_square_rank(square);
    int file = (int)zug_square_file(square);
    ZugBitboard files = zug_bb_file_mask((ZugFile)file);
    ZugBitboard ahead;

    if (file > ZUG_FILE_A) {
        files |= zug_bb_file_mask((ZugFile)(file - 1));
    }
    if (file < ZUG_FILE_H) {
        files |= zug_bb_file_mask((ZugFile)(file + 1));
    }

    if (color == ZUG_WHITE) {
        /* Squares on ranks rank+1 .. 7 (bits 8*(rank+1) .. 63). */
        ahead = ~(((ZugBitboard)1 << (8 * (rank + 1))) - 1);
    } else {
        /* Squares on ranks 0 .. rank-1 (bits 0 .. 8*rank - 1). */
        ahead = (((ZugBitboard)1 << (8 * rank)) - 1);
    }
    return files & ahead;
}

static bool is_passed_pawn(const ZugPosition *pos, ZugColor color,
                           ZugSquare square)
{
    ZugColor enemy = color == ZUG_WHITE ? ZUG_BLACK : ZUG_WHITE;
    ZugBitboard enemy_pawns = pos->pieces[ZUG_PAWN] & pos->colors[enemy];

    return (enemy_pawns & passed_ahead_mask(square, color)) == 0;
}

/* Passed-pawn bonus for one color: PASSED_BONUS per pawn with no
 * enemy pawn strictly ahead on its file or adjacent files. */
static int32_t passed_pawn_score(const ZugPosition *pos, ZugColor color)
{
    ZugBitboard bb = pos->pieces[ZUG_PAWN] & pos->colors[color];
    int32_t bonus = 0;

    while (bb != 0) {
        ZugSquare square = zug_bb_pop_lsb(&bb);

        if (is_passed_pawn(pos, color, square)) {
            bonus += PASSED_BONUS;
        }
    }
    return bonus;
}

static int32_t passed_advancement_score(const ZugPosition *pos, ZugColor color)
{
    ZugBitboard bb = pos->pieces[ZUG_PAWN] & pos->colors[color];
    int32_t bonus = 0;

    while (bb != 0) {
        ZugSquare square = zug_bb_pop_lsb(&bb);
        int rank = (int)zug_square_rank(square);
        int advancement = color == ZUG_WHITE ? rank - (int)ZUG_RANK_2
                                             : (int)ZUG_RANK_7 - rank;

        if (is_passed_pawn(pos, color, square)) {
            bonus += (int32_t)advancement * PASSED_RANK_BONUS;
        }
    }
    return bonus;
}

static int32_t mobility_score(const ZugPosition *pos, ZugColor color)
{
    ZugBitboard pieces = pos->colors[color];
    int32_t mobility = 0;

    while (pieces != 0) {
        ZugSquare square = zug_bb_pop_lsb(&pieces);
        ZugPiece piece = pos->mailbox[square];
        ZugBitboard attacks = zug_attacks_piece(piece, square, pos->occupancy);

        attacks &= ~pos->colors[color];
        mobility += (int32_t)zug_bb_popcount(attacks) * MOBILITY_BONUS;
    }
    return mobility;
}

static ZugBitboard king_zone(const ZugPosition *pos, ZugColor color)
{
    ZugSquare king = zug_bb_lsb(pos->pieces[ZUG_KING] & pos->colors[color]);

    return zug_attacks_king(king) | zug_bb_square(king);
}

static int32_t king_safety_score(const ZugPosition *pos, ZugColor color)
{
    ZugColor enemy = color == ZUG_WHITE ? ZUG_BLACK : ZUG_WHITE;
    ZugBitboard attackers = 0;
    ZugBitboard pieces = pos->colors[enemy];
    ZugBitboard zone = king_zone(pos, color);

    while (pieces != 0) {
        ZugSquare square = zug_bb_pop_lsb(&pieces);
        attackers |=
            zug_attacks_piece(pos->mailbox[square], square, pos->occupancy);
    }
    return -(int32_t)zug_bb_popcount(attackers & zone) * KING_SAFETY_PENALTY;
}

static int32_t pawn_shield_score(const ZugPosition *pos, ZugColor color)
{
    ZugSquare king = zug_bb_lsb(pos->pieces[ZUG_KING] & pos->colors[color]);
    int file = (int)zug_square_file(king);
    int rank = (int)zug_square_rank(king) + (color == ZUG_WHITE ? 1 : -1);
    int32_t bonus = 0;

    if (rank < 0 || rank >= ZUG_RANK_COUNT) {
        return 0;
    }
    for (int offset = -1; offset <= 1; ++offset) {
        int shield_file = file + offset;

        if (shield_file >= 0 && shield_file < ZUG_FILE_COUNT) {
            ZugSquare square =
                zug_square_make((ZugFile)shield_file, (ZugRank)rank);
            if (pos->mailbox[square] == zug_piece_make(color, ZUG_PAWN)) {
                bonus += PAWN_SHIELD_BONUS;
            }
        }
    }
    return bonus;
}

static int phase_value(const ZugPosition *pos)
{
    static const int weights[ZUG_PIECE_TYPE_COUNT] = {0, 1, 1, 2, 4, 0};
    int phase = 0;

    for (int type = ZUG_KNIGHT; type <= ZUG_QUEEN; ++type) {
        phase += weights[type] * zug_bb_popcount(pos->pieces[type]);
    }
    return phase > PHASE_MAX ? PHASE_MAX : phase;
}

static int32_t endgame_phase_score(const ZugPosition *pos, ZugColor color)
{
    ZugSquare king = zug_bb_lsb(pos->pieces[ZUG_KING] & pos->colors[color]);
    int file = (int)zug_square_file(king);
    int rank = (int)zug_square_rank(king);
    int center_file = file <= 3 ? file : 7 - file;
    int center_rank = rank <= 3 ? rank : 7 - rank;
    int centrality = center_file + center_rank;
    int endgame = PHASE_MAX - phase_value(pos);

    return (int32_t)(centrality * endgame * ENDGAME_KING_BONUS / PHASE_MAX);
}

static int32_t rook_open_file_score(const ZugPosition *pos, ZugColor color)
{
    ZugBitboard rooks = pos->pieces[ZUG_ROOK] & pos->colors[color];
    ZugBitboard pawns = pos->pieces[ZUG_PAWN];
    int32_t bonus = 0;

    while (rooks != 0) {
        ZugSquare square = zug_bb_pop_lsb(&rooks);
        ZugFile file = zug_square_file(square);
        ZugBitboard file_pawns = pawns & zug_bb_file_mask(file);
        ZugBitboard friendly_pawns =
            file_pawns & pos->colors[color] & pos->pieces[ZUG_PAWN];

        if (file_pawns == 0) {
            bonus += ROOK_OPEN_FILE_BONUS;
        } else if (friendly_pawns == 0) {
            bonus += ROOK_SEMIOPEN_FILE_BONUS;
        }
    }
    return bonus;
}

static int32_t tempo_score(const ZugPosition *pos, ZugColor color)
{
    return pos->side_to_move == color ? TEMPO_BONUS : 0;
}

/* Bishop-pair bonus for one color: BISHOP_PAIR_BONUS when the color
 * has at least two bishops. */
static int32_t bishop_pair_score(const ZugPosition *pos, ZugColor color)
{
    int bishops = zug_bb_popcount(pos->pieces[ZUG_BISHOP] & pos->colors[color]);

    return (bishops >= 2) ? BISHOP_PAIR_BONUS : 0;
}

ZugEvalScore zug_eval_trace_total(const ZugEvalTrace *trace)
{
    assert(trace != NULL);

    return (
        ZugEvalScore)((trace->material.white - trace->material.black) +
                      (trace->piece_square.white - trace->piece_square.black) +
                      (trace->doubled_pawns.white -
                       trace->doubled_pawns.black) +
                      (trace->isolated_pawns.white -
                       trace->isolated_pawns.black) +
                      (trace->passed_pawns.white - trace->passed_pawns.black) +
                      (trace->bishop_pair.white - trace->bishop_pair.black) +
                      (trace->tempo.white - trace->tempo.black) +
                      (trace->mobility.white - trace->mobility.black) +
                      (trace->king_safety.white - trace->king_safety.black) +
                      (trace->pawn_shield.white - trace->pawn_shield.black) +
                      (trace->endgame_phase.white -
                       trace->endgame_phase.black) +
                      (trace->passed_advancement.white -
                       trace->passed_advancement.black) +
                      (trace->rook_open_file.white -
                       trace->rook_open_file.black));
}

void zug_eval_trace(const ZugPosition *pos, ZugEvalTrace *trace)
{
    assert(pos != NULL);
    assert(trace != NULL);

    trace->material.white = material_score(pos, ZUG_WHITE);
    trace->material.black = material_score(pos, ZUG_BLACK);
    trace->piece_square.white = piece_square_score(pos, ZUG_WHITE);
    trace->piece_square.black = piece_square_score(pos, ZUG_BLACK);
    trace->doubled_pawns.white = doubled_pawn_score(pos, ZUG_WHITE);
    trace->doubled_pawns.black = doubled_pawn_score(pos, ZUG_BLACK);
    trace->isolated_pawns.white = isolated_pawn_score(pos, ZUG_WHITE);
    trace->isolated_pawns.black = isolated_pawn_score(pos, ZUG_BLACK);
    trace->passed_pawns.white = passed_pawn_score(pos, ZUG_WHITE);
    trace->passed_pawns.black = passed_pawn_score(pos, ZUG_BLACK);
    trace->bishop_pair.white = bishop_pair_score(pos, ZUG_WHITE);
    trace->bishop_pair.black = bishop_pair_score(pos, ZUG_BLACK);
    trace->tempo.white = tempo_score(pos, ZUG_WHITE);
    trace->tempo.black = tempo_score(pos, ZUG_BLACK);
    trace->mobility.white = mobility_score(pos, ZUG_WHITE);
    trace->mobility.black = mobility_score(pos, ZUG_BLACK);
    trace->king_safety.white = king_safety_score(pos, ZUG_WHITE);
    trace->king_safety.black = king_safety_score(pos, ZUG_BLACK);
    trace->pawn_shield.white = pawn_shield_score(pos, ZUG_WHITE);
    trace->pawn_shield.black = pawn_shield_score(pos, ZUG_BLACK);
    trace->endgame_phase.white = endgame_phase_score(pos, ZUG_WHITE);
    trace->endgame_phase.black = endgame_phase_score(pos, ZUG_BLACK);
    trace->passed_advancement.white = passed_advancement_score(pos, ZUG_WHITE);
    trace->passed_advancement.black = passed_advancement_score(pos, ZUG_BLACK);
    trace->rook_open_file.white = rook_open_file_score(pos, ZUG_WHITE);
    trace->rook_open_file.black = rook_open_file_score(pos, ZUG_BLACK);
}

ZugEvalScore zug_eval(const ZugPosition *pos)
{
    ZugEvalTrace trace;

    assert(pos != NULL);

    zug_eval_trace(pos, &trace);
    return zug_eval_trace_total(&trace);
}
