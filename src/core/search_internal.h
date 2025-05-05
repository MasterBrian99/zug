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

typedef struct ZugSearchDebug {
    uint64_t repetition_sensitive_tt_bypasses;
} ZugSearchDebug;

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
