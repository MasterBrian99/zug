#ifndef ZUG_SEARCH_INTERNAL_H
#define ZUG_SEARCH_INTERNAL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "zug/repetition.h"
#include "zug/search.h"

#ifdef __cplusplus
extern "C" {
#endif

enum {
    ZUG_SEARCH_INF = ZUG_SEARCH_MATE + 1000
};

/* Private test seam: controls null-move pruning. Default is true (enabled).
 * Set to false in focused tests to compare null-enabled and null-disabled
 * behavior. Not installed or exposed in any public header. */
extern bool zug_search_null_move_enabled;
extern bool zug_search_killer_history_enabled;

typedef struct ZugSearchDebug {
    uint64_t killer_history_cutoffs;
    uint64_t killer_updates;
    uint64_t history_updates;
    uint64_t killer_hits;
    uint64_t history_reorders;
    uint64_t null_attempts;
    uint64_t null_cutoffs;
    uint64_t null_repetition_discards;
    uint64_t null_mate_discards;
    uint64_t repetition_sensitive_tt_bypasses;
    size_t null_history_count_before;
    size_t null_history_count_after;
    uint64_t null_subtree_repetition_checks;
    uint64_t null_subtree_historical_occurrences;
    uint64_t null_subtree_repetition_hits;
    uint64_t null_subtree_tt_bypasses;
    uint64_t null_subtree_tt_store_blocks;
    bool has_null_hash;
    uint64_t null_hash;
    ZugPosition null_parent_position;
    bool has_null_cutoff;
    uint64_t null_cutoff_hash;
    int16_t null_cutoff_depth;
    int32_t null_cutoff_alpha;
    int32_t null_cutoff_beta;
    int32_t null_cutoff_score;
    ZugPosition null_cutoff_position;
    uint64_t null_cutoff_parent_receives;
    uint64_t null_cutoff_parent_lower_stores;
    bool has_null_cutoff_parent;
    uint64_t null_cutoff_parent_hash;
    int16_t null_cutoff_parent_depth;
    int32_t null_cutoff_parent_alpha;
    int32_t null_cutoff_parent_beta;
    int32_t null_cutoff_parent_score;
    ZugMove null_cutoff_parent_move;
    ZugPosition null_cutoff_parent_position;
} ZugSearchDebug;

bool zug_search_null_move_eligible_for_test(const ZugPosition *pos, int depth,
                                            int32_t alpha, int32_t beta,
                                            int ply, bool repetition_sensitive);
bool zug_search_null_score_is_mate_discardable_for_test(int32_t score);
void zug_search_build_null_position_for_test(const ZugPosition *pos,
                                             ZugPosition *out);
void zug_search_windowed_debug(const ZugPosition *pos, int depth, int32_t alpha,
                               int32_t beta, ZugTranspositionTable *table,
                               ZugSearchResult *result, ZugSearchDebug *debug);
void zug_search_windowed_history_debug(const ZugPosition *pos,
                                       const ZugHistory *initial_history,
                                       int depth, int32_t alpha, int32_t beta,
                                       ZugTranspositionTable *table,
                                       ZugSearchResult *result,
                                       ZugSearchDebug *debug);
void zug_search_windowed_history_child_debug(
    const ZugPosition *parent, const ZugHistory *initial_history, ZugMove move,
    int depth, int32_t alpha, int32_t beta, ZugTranspositionTable *table,
    ZugSearchResult *result, ZugSearchDebug *debug);

typedef struct ZugSearchRun {
    ZugSearchControl *control;
    uint64_t node_limit;
    int64_t time_budget_ms;
    int64_t start_ms;
    uint64_t visited;
    bool aborted;
    const ZugMove *root_moves;
    size_t root_move_count;
} ZugSearchRun;

void zug_search_windowed(const ZugPosition *pos, int depth, int32_t alpha,
                         int32_t beta, ZugTranspositionTable *table,
                         ZugSearchResult *result);

void zug_search_windowed_controlled(const ZugPosition *pos, int depth,
                                    int32_t alpha, int32_t beta,
                                    ZugTranspositionTable *table,
                                    ZugSearchRun *run, ZugSearchResult *result);

/* The declarations above are private and are never installed. */

#ifdef __cplusplus
}
#endif

#endif
