#include <limits.h>
#include <stdint.h>
#include <string.h>

#include "unity.h"
#include "zug/time_control.h"

void setUp(void) {}
void tearDown(void) {}

static ZugTimeControl white_control(void)
{
    return (ZugTimeControl){
        .white_time_ms = 60000,
        .black_time_ms = 1000,
        .white_increment_ms = 100,
        .black_increment_ms = 900,
        .moves_to_go = 40,
        .side_to_move = ZUG_WHITE,
    };
}

static void test_white_and_black_clocks_are_selected(void)
{
    ZugTimeControl control = white_control();

    TEST_ASSERT_EQUAL_INT64(1550, zug_time_control_budget_ms(&control));
    control.side_to_move = ZUG_BLACK;
    TEST_ASSERT_EQUAL_INT64(875, zug_time_control_budget_ms(&control));
}

static void test_default_and_explicit_moves_to_go(void)
{
    ZugTimeControl control = white_control();

    control.white_time_ms = 3000;
    control.white_increment_ms = 0;
    control.moves_to_go = 0;
    TEST_ASSERT_EQUAL_INT64(50, zug_time_control_budget_ms(&control));
    control.moves_to_go = 10;
    TEST_ASSERT_EQUAL_INT64(250, zug_time_control_budget_ms(&control));
}

static void test_margin_and_zero_remaining_time(void)
{
    ZugTimeControl control = white_control();

    control.white_time_ms = 49;
    control.white_increment_ms = 0;
    control.moves_to_go = 1;
    TEST_ASSERT_EQUAL_INT64(0, zug_time_control_budget_ms(&control));
    control.white_time_ms = 0;
    TEST_ASSERT_EQUAL_INT64(0, zug_time_control_budget_ms(&control));
}

static void test_increment_is_capped_by_remaining_time(void)
{
    ZugTimeControl control = white_control();

    control.white_time_ms = 100;
    control.white_increment_ms = 10000;
    control.moves_to_go = 1;
    TEST_ASSERT_EQUAL_INT64(50, zug_time_control_budget_ms(&control));
}

static void test_negative_inputs_are_safe(void)
{
    ZugTimeControl control = white_control();

    control.white_time_ms = -1;
    control.white_increment_ms = -1;
    control.moves_to_go = -1;
    TEST_ASSERT_EQUAL_INT64(0, zug_time_control_budget_ms(&control));
    control.side_to_move = ZUG_COLOR_NONE;
    TEST_ASSERT_EQUAL_INT64(0, zug_time_control_budget_ms(&control));
}

static void test_large_inputs_do_not_overflow(void)
{
    ZugTimeControl control = white_control();

    control.white_time_ms = INT64_MAX;
    control.white_increment_ms = INT64_MAX;
    control.moves_to_go = 1;
    TEST_ASSERT_EQUAL_INT64(INT64_MAX - ZUG_TIME_CONTROL_SAFETY_MARGIN_MS,
                            zug_time_control_budget_ms(&control));
}

static void test_budget_is_deterministic_and_does_not_mutate_input(void)
{
    ZugTimeControl control = white_control();
    ZugTimeControl snapshot;
    int64_t first;
    int64_t second;

    memcpy(&snapshot, &control, sizeof(control));
    first = zug_time_control_budget_ms(&control);
    second = zug_time_control_budget_ms(&control);
    TEST_ASSERT_EQUAL_INT64(first, second);
    TEST_ASSERT_EQUAL_MEMORY(&snapshot, &control, sizeof(control));
    TEST_ASSERT_TRUE(first >= 0);
    TEST_ASSERT_TRUE(first <= control.white_time_ms);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_white_and_black_clocks_are_selected);
    RUN_TEST(test_default_and_explicit_moves_to_go);
    RUN_TEST(test_margin_and_zero_remaining_time);
    RUN_TEST(test_increment_is_capped_by_remaining_time);
    RUN_TEST(test_negative_inputs_are_safe);
    RUN_TEST(test_large_inputs_do_not_overflow);
    RUN_TEST(test_budget_is_deterministic_and_does_not_mutate_input);
    return UNITY_END();
}
