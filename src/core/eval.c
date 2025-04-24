#include "zug/eval.h"

#include <assert.h>
#include <stddef.h>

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
    TEMPO_BONUS = 10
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

static int32_t tempo_score(const ZugPosition *pos, ZugColor color)
{
    return pos->side_to_move == color ? TEMPO_BONUS : 0;
}

ZugEvalScore zug_eval_trace_total(const ZugEvalTrace *trace)
{
    assert(trace != NULL);

    return (
        ZugEvalScore)((trace->material.white - trace->material.black) +
                      (trace->piece_square.white - trace->piece_square.black) +
                      (trace->tempo.white - trace->tempo.black));
}

void zug_eval_trace(const ZugPosition *pos, ZugEvalTrace *trace)
{
    assert(pos != NULL);
    assert(trace != NULL);

    trace->material.white = material_score(pos, ZUG_WHITE);
    trace->material.black = material_score(pos, ZUG_BLACK);
    trace->piece_square.white = piece_square_score(pos, ZUG_WHITE);
    trace->piece_square.black = piece_square_score(pos, ZUG_BLACK);
    trace->tempo.white = tempo_score(pos, ZUG_WHITE);
    trace->tempo.black = tempo_score(pos, ZUG_BLACK);
}

ZugEvalScore zug_eval(const ZugPosition *pos)
{
    ZugEvalTrace trace;

    assert(pos != NULL);

    zug_eval_trace(pos, &trace);
    return zug_eval_trace_total(&trace);
}
