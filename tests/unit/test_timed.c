#include <stdint.h>
#include <string.h>

#include "search_internal.h"
#include "unity.h"
#include "zug/fen.h"
#include "zug/legal.h"
#include "zug/search.h"
#include "zug/time.h"

#define START_FEN "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"
#define MATERIAL_FEN "4k3/8/8/8/8/3q4/8/3RK3 w - - 0 1"
#define MATE_IN_1_FEN "6k1/5ppp/8/8/8/8/8/R3K3 w - - 0 1"
#define STALEMATE_FEN "7k/5K2/6Q1/8/8/8/8/8 b - - 0 1"
#define FALLBACK_FEN                                                           \
    "4k1r1/n2q2b1/1p2P2p/1P1p2p1/pRQp1n2/6P1/P1P2NbP/6KR b - - 4 29"

enum {
    TT_ENTRY_COUNT = 1024,
    CALLBACK_CAPACITY = ZUG_SEARCH_MAX_DEPTH
};

typedef struct CallbackLog {
    int count;
    int depths[CALLBACK_CAPACITY];
    int32_t scores[CALLBACK_CAPACITY];
    uint64_t nodes[CALLBACK_CAPACITY];
} CallbackLog;

void setUp(void) {}
void tearDown(void) {}

static void load_position(const char *fen, ZugPosition *position)
{
    TEST_ASSERT_TRUE(zug_fen_parse(fen, position, NULL));
}

static void record_iteration(int depth, int32_t score, uint64_t nodes,
                             void *context)
{
    CallbackLog *log = context;

    TEST_ASSERT_TRUE(log->count < CALLBACK_CAPACITY);
    log->depths[log->count] = depth;
    log->scores[log->count] = score;
    log->nodes[log->count] = nodes;
    ++log->count;
}

static bool contains_legal_move(const ZugPosition *position, ZugMove move)
{
    ZugMove legal[ZUG_MOVE_LIST_MAX];
    size_t count = zug_move_gen_legal(position, legal, ZUG_MOVE_LIST_MAX);

    for (size_t i = 0; i < count; ++i) {
        if (legal[i] == move) {
            return true;
        }
    }
    return false;
}

static void test_clock_is_monotonic(void)
{
    const int64_t first = zug_time_monotonic_ms();
    const int64_t second = zug_time_monotonic_ms();

    TEST_ASSERT_TRUE(first >= 0);
    TEST_ASSERT_TRUE(second >= first);
}

static void test_budgetless_matches_fixed_depth(void)
{
    ZugPosition position;
    ZugSearchOptions fixed_options = {.depth = 2, .table = NULL};
    ZugSearchResult fixed;
    ZugIterativeOptions iterative_options = {
        .max_depth = 2,
        .time_budget_ms = 0,
        .table = NULL,
        .on_iteration = NULL,
        .callback_context = NULL,
    };
    ZugIterativeResult iterative;

    load_position(START_FEN, &position);
    zug_search(&position, &fixed_options, &fixed);
    zug_search_iterative(&position, &iterative_options, &iterative);
    TEST_ASSERT_EQUAL(fixed.best_move, iterative.best_move);
    TEST_ASSERT_EQUAL_INT32(fixed.score, iterative.score);
    TEST_ASSERT_EQUAL_UINT64(UINT64_C(377), iterative.nodes);
    TEST_ASSERT_EQUAL_INT(2, iterative.depth_completed);
}

static void test_budgetless_material_result(void)
{
    ZugPosition position;
    ZugIterativeOptions options = {
        .max_depth = 2,
        .time_budget_ms = 0,
        .table = NULL,
        .on_iteration = NULL,
        .callback_context = NULL,
    };
    ZugIterativeResult result;

    load_position(MATERIAL_FEN, &position);
    zug_search_iterative(&position, &options, &result);
    TEST_ASSERT_EQUAL_UINT64(UINT64_C(46), result.nodes);
    TEST_ASSERT_EQUAL_INT(2, result.depth_completed);
    TEST_ASSERT_EQUAL_INT32(552, result.score);
}

static void test_callback_contract(void)
{
    ZugPosition position;
    CallbackLog log = {0};
    ZugIterativeOptions options = {
        .max_depth = 2,
        .time_budget_ms = 0,
        .table = NULL,
        .on_iteration = record_iteration,
        .callback_context = &log,
    };
    ZugIterativeResult result;

    load_position(START_FEN, &position);
    zug_search_iterative(&position, &options, &result);

    TEST_ASSERT_EQUAL_INT(2, log.count);
    TEST_ASSERT_EQUAL_INT(1, log.depths[0]);
    TEST_ASSERT_EQUAL_INT(2, log.depths[1]);
    TEST_ASSERT_EQUAL_INT32(44, log.scores[0]);
    TEST_ASSERT_EQUAL_INT32(10, log.scores[1]);
    TEST_ASSERT_EQUAL_UINT64(UINT64_C(41), log.nodes[0]);
    TEST_ASSERT_EQUAL_UINT64(UINT64_C(377), log.nodes[1]);
    TEST_ASSERT_EQUAL_UINT64(log.nodes[1], result.nodes);
    TEST_ASSERT_EQUAL_INT(2, result.depth_completed);
}

static void test_iterative_terminal_and_mate_bypass(void)
{
    static const char *const fens[] = {MATE_IN_1_FEN, STALEMATE_FEN};

    for (size_t case_index = 0; case_index < sizeof(fens) / sizeof(fens[0]);
         ++case_index) {
        ZugPosition position;
        CallbackLog log = {0};
        ZugIterativeOptions options = {
            .max_depth = 3,
            .time_budget_ms = 0,
            .table = NULL,
            .on_iteration = record_iteration,
            .callback_context = &log,
        };
        ZugIterativeResult result;
        uint64_t expected_nodes = 0;

        load_position(fens[case_index], &position);
        zug_search_iterative(&position, &options, &result);
        TEST_ASSERT_EQUAL_INT(3, log.count);
        for (int depth = 1; depth <= 3; ++depth) {
            ZugSearchOptions fixed_options = {.depth = depth, .table = NULL};
            ZugSearchResult fixed;

            zug_search(&position, &fixed_options, &fixed);
            expected_nodes += fixed.nodes;
            TEST_ASSERT_EQUAL_INT32(fixed.score, log.scores[depth - 1]);
            TEST_ASSERT_EQUAL_UINT64(expected_nodes, log.nodes[depth - 1]);
            TEST_ASSERT_EQUAL_INT(depth, log.depths[depth - 1]);
        }
        TEST_ASSERT_EQUAL_UINT64(expected_nodes, result.nodes);
        TEST_ASSERT_EQUAL_INT(3, result.depth_completed);
        if (case_index == 0) {
            TEST_ASSERT_EQUAL_INT32(ZUG_SEARCH_MATE - 1, result.score);
        } else {
            TEST_ASSERT_EQUAL_INT32(0, result.score);
            TEST_ASSERT_EQUAL_INT(ZUG_MOVE_NONE, result.best_move);
        }
    }
}

static void test_iterative_fallback_contract(void)
{
    ZugPosition position;
    CallbackLog log = {0};
    ZugIterativeOptions options = {
        .max_depth = 2,
        .time_budget_ms = 0,
        .table = NULL,
        .on_iteration = record_iteration,
        .callback_context = &log,
    };
    ZugSearchOptions fixed_options = {.depth = 2, .table = NULL};
    ZugSearchResult fixed;
    ZugIterativeResult iterative;

    load_position(FALLBACK_FEN, &position);
    zug_search_iterative(&position, &options, &iterative);
    zug_search(&position, &fixed_options, &fixed);

    TEST_ASSERT_EQUAL_INT(2, log.count);
    TEST_ASSERT_EQUAL_INT32(589, log.scores[0]);
    TEST_ASSERT_EQUAL_UINT64(UINT64_C(184), log.nodes[0]);
    TEST_ASSERT_EQUAL_INT32(1022, log.scores[1]);
    TEST_ASSERT_EQUAL_UINT64(UINT64_C(6033), log.nodes[1]);
    TEST_ASSERT_EQUAL_INT(fixed.best_move, iterative.best_move);
    TEST_ASSERT_EQUAL_INT32(fixed.score, iterative.score);
    TEST_ASSERT_EQUAL_INT32(1022, iterative.score);
    TEST_ASSERT_EQUAL_UINT64(log.nodes[1], iterative.nodes);
    TEST_ASSERT_TRUE(iterative.nodes > fixed.nodes);
}

static void test_iterative_warm_cold_agreement(void)
{
    static ZugTTPackedEntry entries[TT_ENTRY_COUNT];
    ZugPosition position;
    ZugPosition snapshot;
    ZugTranspositionTable table;
    ZugIterativeOptions no_table_options = {
        .max_depth = 3,
        .time_budget_ms = 0,
        .table = NULL,
        .on_iteration = NULL,
        .callback_context = NULL,
    };
    ZugIterativeOptions table_options = no_table_options;
    ZugIterativeResult cold;
    ZugIterativeResult fresh;
    ZugIterativeResult warm;

    load_position(START_FEN, &position);
    memcpy(&snapshot, &position, sizeof(position));
    zug_tt_init(&table, entries, TT_ENTRY_COUNT);
    zug_search_iterative(&position, &no_table_options, &cold);

    table_options.table = &table;
    zug_tt_clear(&table);
    zug_search_iterative(&position, &table_options, &fresh);
    zug_search_iterative(&position, &table_options, &warm);

    TEST_ASSERT_EQUAL_INT(cold.best_move, fresh.best_move);
    TEST_ASSERT_EQUAL_INT32(cold.score, fresh.score);
    TEST_ASSERT_EQUAL_INT(cold.depth_completed, fresh.depth_completed);
    TEST_ASSERT_EQUAL_INT(cold.best_move, warm.best_move);
    TEST_ASSERT_EQUAL_INT32(cold.score, warm.score);
    TEST_ASSERT_EQUAL_INT(cold.depth_completed, warm.depth_completed);
    TEST_ASSERT_TRUE(contains_legal_move(&position, warm.best_move));
    TEST_ASSERT_EQUAL_MEMORY(&snapshot, &position, sizeof(position));
}

static void test_iterative_determinism(void)
{
    ZugPosition position;
    ZugIterativeOptions options = {
        .max_depth = 3,
        .time_budget_ms = 0,
        .table = NULL,
        .on_iteration = NULL,
        .callback_context = NULL,
    };
    ZugIterativeResult first;
    ZugIterativeResult second;

    load_position(MATERIAL_FEN, &position);
    zug_search_iterative(&position, &options, &first);
    zug_search_iterative(&position, &options, &second);
    TEST_ASSERT_EQUAL_INT(first.best_move, second.best_move);
    TEST_ASSERT_EQUAL_INT32(first.score, second.score);
    TEST_ASSERT_EQUAL_UINT64(first.nodes, second.nodes);
    TEST_ASSERT_EQUAL_INT(first.depth_completed, second.depth_completed);
}

static void test_iterative_null_aspiration(void)
{
    ZugPosition position;
    ZugIterativeOptions options = {
        .max_depth = 5,
        .time_budget_ms = 0,
        .table = NULL,
        .on_iteration = NULL,
        .callback_context = NULL,
    };
    ZugIterativeResult enabled;
    ZugIterativeResult disabled;

    load_position(MATERIAL_FEN, &position);
    zug_search_null_move_enabled = true;
    zug_search_iterative(&position, &options, &enabled);
    zug_search_null_move_enabled = false;
    zug_search_iterative(&position, &options, &disabled);
    zug_search_null_move_enabled = true;

    TEST_ASSERT_EQUAL_INT(enabled.best_move, disabled.best_move);
    TEST_ASSERT_EQUAL_INT32(enabled.score, disabled.score);
    TEST_ASSERT_EQUAL_INT(enabled.depth_completed, disabled.depth_completed);
    TEST_ASSERT_TRUE(enabled.nodes < disabled.nodes);
    TEST_ASSERT_TRUE(enabled.nodes > 0);
}

static void test_iterative_null_callback_cumulative(void)
{
    ZugPosition position;
    CallbackLog log = {0};
    ZugIterativeOptions options = {
        .max_depth = 5,
        .time_budget_ms = 0,
        .table = NULL,
        .on_iteration = record_iteration,
        .callback_context = &log,
    };
    ZugIterativeResult result;

    load_position(MATERIAL_FEN, &position);
    zug_search_null_move_enabled = true;
    zug_search_iterative(&position, &options, &result);
    zug_search_null_move_enabled = true;

    TEST_ASSERT_EQUAL_INT(5, log.count);
    TEST_ASSERT_EQUAL_INT(5, result.depth_completed);
    TEST_ASSERT_EQUAL_UINT64(log.nodes[log.count - 1], result.nodes);
    for (int i = 1; i < log.count; ++i) {
        TEST_ASSERT_TRUE(log.depths[i] > log.depths[i - 1]);
        TEST_ASSERT_TRUE(log.nodes[i] > log.nodes[i - 1]);
    }
}

static void test_controlled_cancel_before_search(void)
{
    ZugPosition position;
    ZugSearchControl control;
    ZugControlledOptions options = {
        .max_depth = 8,
        .control = &control,
    };
    ZugControlledResult result;

    load_position(START_FEN, &position);
    zug_search_control_init(&control);
    zug_search_control_stop(&control);
    zug_search_controlled(&position, &options, &result);
    TEST_ASSERT_TRUE(result.aborted);
    TEST_ASSERT_FALSE(result.completed);
    TEST_ASSERT_EQUAL_INT(0, result.depth_completed);
    TEST_ASSERT_TRUE(contains_legal_move(&position, result.best_move));
}

static void test_controlled_node_limit_and_last_completed(void)
{
    ZugPosition position;
    CallbackLog log = {0};
    ZugSearchControl control;
    ZugControlledOptions options = {
        .max_depth = ZUG_SEARCH_MAX_DEPTH,
        .node_limit = 500,
        .control = &control,
        .on_iteration = record_iteration,
        .callback_context = &log,
    };
    ZugControlledResult result;

    load_position(START_FEN, &position);
    zug_search_control_init(&control);
    zug_search_controlled(&position, &options, &result);
    TEST_ASSERT_TRUE(result.aborted);
    TEST_ASSERT_TRUE(result.completed);
    TEST_ASSERT_TRUE(result.depth_completed >= 1);
    TEST_ASSERT_EQUAL_INT(result.depth_completed, log.count);
    TEST_ASSERT_TRUE(result.nodes >= options.node_limit);
    TEST_ASSERT_TRUE(contains_legal_move(&position, result.best_move));
}

static void test_controlled_searchmoves_restriction(void)
{
    ZugPosition position;
    ZugMove move;
    ZugMove moves[1];
    ZugMoveParseError move_error;
    ZugControlledOptions options = {
        .max_depth = 1,
        .searchmoves = moves,
        .searchmove_count = 1,
    };
    ZugControlledResult result;
    char move_name[ZUG_MOVE_NAME_SIZE];

    load_position(START_FEN, &position);
    TEST_ASSERT_TRUE(zug_move_parse("e2e4", &position, &move, &move_error));
    TEST_ASSERT_TRUE(zug_move_is_legal(&position, move));
    moves[0] = move;
    zug_search_controlled(&position, &options, &result);
    TEST_ASSERT_TRUE(result.completed);
    TEST_ASSERT_EQUAL_UINT32((uint32_t)move, (uint32_t)result.best_move);
    TEST_ASSERT_TRUE(
        zug_move_name(result.best_move, move_name, sizeof(move_name)) >= 0);
}

static void test_controlled_terminal_completion(void)
{
    ZugPosition position;
    ZugControlledOptions options = {.max_depth = 4};
    ZugControlledResult result;

    load_position(STALEMATE_FEN, &position);
    zug_search_controlled(&position, &options, &result);
    TEST_ASSERT_TRUE(result.completed);
    TEST_ASSERT_FALSE(result.aborted);
    TEST_ASSERT_EQUAL_INT(0, result.depth_completed);
    TEST_ASSERT_TRUE(zug_move_is_none(result.best_move));
}

static void test_budget_returns_legal_move(void)
{
    ZugPosition position;
    ZugIterativeOptions options = {
        .max_depth = ZUG_SEARCH_MAX_DEPTH,
        .time_budget_ms = 20,
        .table = NULL,
        .on_iteration = NULL,
        .callback_context = NULL,
    };
    ZugIterativeResult result;

    load_position(START_FEN, &position);
    zug_search_iterative(&position, &options, &result);
    TEST_ASSERT_TRUE(result.depth_completed >= 1);
    TEST_ASSERT_TRUE(result.nodes > 0);
    TEST_ASSERT_TRUE(contains_legal_move(&position, result.best_move));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_clock_is_monotonic);
    RUN_TEST(test_budgetless_matches_fixed_depth);
    RUN_TEST(test_budgetless_material_result);
    RUN_TEST(test_callback_contract);
    RUN_TEST(test_iterative_terminal_and_mate_bypass);
    RUN_TEST(test_iterative_fallback_contract);
    RUN_TEST(test_iterative_warm_cold_agreement);
    RUN_TEST(test_iterative_determinism);
    RUN_TEST(test_iterative_null_aspiration);
    RUN_TEST(test_iterative_null_callback_cumulative);
    RUN_TEST(test_controlled_cancel_before_search);
    RUN_TEST(test_controlled_node_limit_and_last_completed);
    RUN_TEST(test_controlled_searchmoves_restriction);
    RUN_TEST(test_controlled_terminal_completion);
    RUN_TEST(test_budget_returns_legal_move);
    return UNITY_END();
}
