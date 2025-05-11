#include "zug/search.h"

#include <assert.h>
#include <stdint.h>

#include "search_internal.h"
#include "zug/legal.h"
#include "zug/movegen.h"
#include "zug/time.h"

enum {
    ZUG_ASPIRATION_INITIAL_HALF_WINDOW = 32,
    ZUG_ASPIRATION_MAX_RETRIES = 4
};

static int32_t clamp_window_bound(int64_t value)
{
    if (value < -ZUG_SEARCH_INF) {
        return -ZUG_SEARCH_INF;
    }
    if (value > ZUG_SEARCH_INF) {
        return ZUG_SEARCH_INF;
    }
    return (int32_t)value;
}

static bool score_is_mate(int32_t score)
{
    return score >= ZUG_SEARCH_MATE_BOUND || score <= -ZUG_SEARCH_MATE_BOUND;
}

static void aspiration_bounds(int32_t center, int64_t half_window,
                              int32_t *alpha, int32_t *beta)
{
    assert(alpha != NULL);
    assert(beta != NULL);

    *alpha = clamp_window_bound((int64_t)center - half_window);
    *beta = clamp_window_bound((int64_t)center + half_window);
    assert(*alpha < *beta);
}

static bool search_iteration_controlled(const ZugPosition *pos, int depth,
                                        bool use_aspiration, int32_t center,
                                        ZugTranspositionTable *table,
                                        ZugSearchRun *run, uint64_t *nodes,
                                        ZugSearchResult *completed)
{
    ZugSearchResult attempt;

    if (!use_aspiration) {
        zug_search_windowed_controlled(pos, depth, -ZUG_SEARCH_INF,
                                       ZUG_SEARCH_INF, table, run, &attempt);
        *nodes += attempt.nodes;
        if (run->aborted) {
            return false;
        }
        *completed = attempt;
        return true;
    }

    int32_t alpha;
    int32_t beta;
    aspiration_bounds(center, ZUG_ASPIRATION_INITIAL_HALF_WINDOW, &alpha,
                      &beta);

    for (int retry = 0; retry <= ZUG_ASPIRATION_MAX_RETRIES; ++retry) {
        const int64_t half_window = (int64_t)ZUG_ASPIRATION_INITIAL_HALF_WINDOW
                                    << retry;

        zug_search_windowed_controlled(pos, depth, alpha, beta, table, run,
                                       &attempt);
        *nodes += attempt.nodes;
        if (run->aborted) {
            return false;
        }

        if (attempt.score > alpha && attempt.score < beta) {
            *completed = attempt;
            return true;
        }

        if (retry == ZUG_ASPIRATION_MAX_RETRIES) {
            break;
        }

        if (attempt.score <= alpha) {
            alpha = clamp_window_bound((int64_t)center -
                                       (half_window * INT64_C(2)));
        } else {
            assert(attempt.score >= beta);
            beta = clamp_window_bound((int64_t)center +
                                      (half_window * INT64_C(2)));
        }
        if (alpha <= -ZUG_SEARCH_INF && beta >= ZUG_SEARCH_INF) {
            break;
        }
        assert(alpha < beta);
    }

    zug_search_windowed_controlled(pos, depth, -ZUG_SEARCH_INF, ZUG_SEARCH_INF,
                                   table, run, &attempt);
    *nodes += attempt.nodes;
    if (run->aborted) {
        return false;
    }
    *completed = attempt;
    return true;
}

void zug_search_control_init(ZugSearchControl *control)
{
    assert(control != NULL);
    atomic_init(&control->stop_requested, false);
    atomic_init(&control->ponderhit, false);
    control->node_limit = 0;
    control->time_budget_ms = 0;
    control->infinite = false;
    control->ponder = false;
}

void zug_search_control_stop(ZugSearchControl *control)
{
    assert(control != NULL);
    atomic_store_explicit(&control->stop_requested, true, memory_order_relaxed);
}

void zug_search_control_ponderhit(ZugSearchControl *control)
{
    assert(control != NULL);
    atomic_store_explicit(&control->ponderhit, true, memory_order_relaxed);
}

void zug_search_iterative(const ZugPosition *pos,
                          const ZugIterativeOptions *options,
                          ZugIterativeResult *result)
{
    assert(pos != NULL);
    assert(options != NULL);
    assert(result != NULL);
    assert(options->max_depth >= 1);
    assert(options->max_depth <= ZUG_SEARCH_MAX_DEPTH);

    result->best_move = ZUG_MOVE_NONE;
    result->score = 0;
    result->nodes = 0;
    result->depth_completed = 0;

    const int64_t start =
        options->time_budget_ms > 0 ? zug_time_monotonic_ms() : 0;

    for (int depth = 1; depth <= options->max_depth; ++depth) {
        if (depth > 1 && options->time_budget_ms > 0) {
            const int64_t elapsed = zug_time_monotonic_ms() - start;
            if (elapsed >= options->time_budget_ms) {
                break;
            }
        }

        const bool use_aspiration = depth > 1 && !score_is_mate(result->score);
        ZugSearchResult completed;
        ZugSearchRun run = {0};

        if (!search_iteration_controlled(pos, depth, use_aspiration,
                                         result->score, options->table, &run,
                                         &result->nodes, &completed)) {
            break;
        }
        result->best_move = completed.best_move;
        result->score = completed.score;
        result->depth_completed = depth;

        if (options->on_iteration != NULL) {
            options->on_iteration(depth, result->score, result->nodes,
                                  options->callback_context);
        }
    }
}

void zug_search_controlled(const ZugPosition *pos,
                           const ZugControlledOptions *options,
                           ZugControlledResult *result)
{
    ZugSearchControl local_control;
    ZugSearchControl *control;
    ZugSearchRun run;
    ZugMove legal_moves[ZUG_MOVE_LIST_MAX];
    size_t legal_count;
    int64_t start;

    assert(pos != NULL);
    assert(options != NULL);
    assert(result != NULL);
    assert(options->max_depth >= 1);
    assert(options->max_depth <= ZUG_SEARCH_MAX_DEPTH);
    assert(options->mate_limit >= 0);
    assert(options->searchmove_count == 0 || options->searchmoves != NULL);

    control = options->control;
    if (control == NULL) {
        zug_search_control_init(&local_control);
        control = &local_control;
    }
    result->best_move = ZUG_MOVE_NONE;
    result->score = 0;
    result->nodes = 0;
    result->depth_completed = 0;
    result->completed = false;
    result->aborted = false;

    legal_count = zug_move_gen_legal(pos, legal_moves, ZUG_MOVE_LIST_MAX);
    for (size_t i = 0; i < options->searchmove_count; ++i) {
        bool found = false;

        for (size_t j = 0; j < legal_count; ++j) {
            if (options->searchmoves[i] == legal_moves[j]) {
                found = true;
                break;
            }
        }
        if (!found) {
            result->aborted = true;
            return;
        }
        for (size_t j = 0; j < i; ++j) {
            if (options->searchmoves[i] == options->searchmoves[j]) {
                result->aborted = true;
                return;
            }
        }
    }
    if (legal_count == 0) {
        result->completed = true;
        return;
    }

    run.control = control;
    run.node_limit = options->node_limit;
    run.time_budget_ms = options->time_budget_ms;
    run.start_ms = options->time_budget_ms > 0 ? zug_time_monotonic_ms() : 0;
    run.visited = 0;
    run.aborted = false;
    run.root_moves = options->searchmoves;
    run.root_move_count = options->searchmove_count;
    start = run.start_ms;

    for (int depth = 1; control->infinite || depth <= options->max_depth;
         ++depth) {
        ZugSearchResult completed;
        bool use_aspiration = depth > 1 && !score_is_mate(result->score);
        if (depth > options->max_depth) {
            depth = options->max_depth;
        }

        if (depth > 1 && options->time_budget_ms > 0 &&
            !(control->ponder && !atomic_load_explicit(&control->ponderhit,
                                                       memory_order_relaxed)) &&
            zug_time_monotonic_ms() - start >= options->time_budget_ms) {
            break;
        }
        if (!search_iteration_controlled(pos, depth, use_aspiration,
                                         result->score, options->table, &run,
                                         &result->nodes, &completed)) {
            result->aborted = true;
            break;
        }
        result->best_move = completed.best_move;
        result->score = completed.score;
        result->depth_completed = depth;
        result->completed = true;
        if (options->on_iteration != NULL) {
            options->on_iteration(depth, result->score, result->nodes,
                                  options->callback_context);
        }
        if (options->mate_limit > 0 && score_is_mate(result->score)) {
            int32_t mate_distance = result->score >= 0
                                        ? ZUG_SEARCH_MATE - result->score
                                        : ZUG_SEARCH_MATE + result->score;
            int32_t mate_plies = (mate_distance + 1) / 2;

            if (mate_plies <= options->mate_limit) {
                break;
            }
        }
    }
    if (run.aborted) {
        result->aborted = true;
    }
    if (result->depth_completed == 0) {
        result->best_move = legal_moves[0];
    }
}
