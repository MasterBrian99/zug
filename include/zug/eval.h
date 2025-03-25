#ifndef ZUG_EVAL_H
#define ZUG_EVAL_H

/*
 * Classical static evaluation.
 *
 * All scores are integer centipawns from WHITE's perspective
 * (positive = advantage for White), computed per-term by
 * zug_eval_trace; zug_eval is the summed total. The evaluation is
 * deterministic, pure, allocation-free, and independent of the side
 * to move. Search converts to side-to-move perspective later; the
 * transposition table's value field carries these scores.
 *
 * Term set: material, piece-square tables, doubled/isolated pawns,
 * passed pawns, bishop pair, tempo, mobility, king safety, pawn shield,
 * endgame phase, passed-pawn advancement, and rook open-file activity.
 */

#include <stdint.h>

#include "zug/position.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef int32_t ZugEvalScore; /* centipawns, White's perspective */

/* One evaluation term, split by color. white is White's contribution
 * (positive = good for White); black is Black's contribution
 * (positive = good for Black). Penalty terms are negative on the
 * penalized side. The term's net effect on the white-perspective
 * score is (white - black). */
typedef struct ZugEvalTerm {
    int32_t white;
    int32_t black;
} ZugEvalTerm;

/* Per-term evaluation breakdown, white-perspective convention. The
 * total white-perspective score is the sum over all terms of
 * (white - black); there is no separate total field — use
 * zug_eval_trace_total. */
typedef struct ZugEvalTrace {
    ZugEvalTerm material;
    ZugEvalTerm piece_square;
    ZugEvalTerm doubled_pawns;
    ZugEvalTerm isolated_pawns;
    ZugEvalTerm passed_pawns;
    ZugEvalTerm bishop_pair;
    ZugEvalTerm tempo;
    ZugEvalTerm mobility;
    ZugEvalTerm king_safety;
    ZugEvalTerm pawn_shield;
    ZugEvalTerm endgame_phase;
    ZugEvalTerm passed_advancement;
    ZugEvalTerm rook_open_file;
} ZugEvalTrace;

/* Total score of pos in centipawns, from White's perspective.
 * Equivalent to filling a ZugEvalTrace and returning
 * zug_eval_trace_total of it (single implementation path). pos must
 * not be NULL (asserted). */
ZugEvalScore zug_eval(const ZugPosition *pos);

/* Fill *trace with the per-term breakdown of pos. pos and trace must
 * not be NULL (asserted). */
void zug_eval_trace(const ZugPosition *pos, ZugEvalTrace *trace);

/* Sum over the trace's terms of (white - black): the total
 * white-perspective score. trace must not be NULL (asserted). */
ZugEvalScore zug_eval_trace_total(const ZugEvalTrace *trace);

#ifdef __cplusplus
}
#endif

#endif
