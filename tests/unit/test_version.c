#include <stdio.h>
#include <string.h>

#include "unity.h"
#include "zug/version.h"

#define VER_MAJOR 0
#define VER_MINOR 2
#define VER_PATCH 0
#define VER_STRING "0.2.0"

void setUp(void) {}

void tearDown(void) {}

static void test_version_string_is_not_empty(void)
{
    const char *version = zug_version_string();
    TEST_ASSERT_NOT_NULL(version);
    /* TEST_ASSERT_NOT_NULL aborts the test on NULL, so `version` is
     * non-NULL here; cppcheck does not model Unity's abort-on-failure
     * and would otherwise report a false positive. */
    // cppcheck-suppress nullPointerRedundantCheck
    TEST_ASSERT_GREATER_THAN_size_t(0, strlen(version));
}

static void test_version_components_are_consistent(void)
{
    char expected[32];
    int written =
        snprintf(expected, sizeof(expected), "%d.%d.%d", zug_version_major(),
                 zug_version_minor(), zug_version_patch());
    TEST_ASSERT_GREATER_THAN_INT(0, written);
    TEST_ASSERT_LESS_THAN_size_t(sizeof(expected), (size_t)written);
    TEST_ASSERT_EQUAL_STRING(expected, zug_version_string());
}

static void test_version_matches_project_version(void)
{
    TEST_ASSERT_EQUAL_INT(VER_MAJOR, zug_version_major());
    TEST_ASSERT_EQUAL_INT(VER_MINOR, zug_version_minor());
    TEST_ASSERT_EQUAL_INT(VER_PATCH, zug_version_patch());
    TEST_ASSERT_EQUAL_STRING(VER_STRING, zug_version_string());
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_version_string_is_not_empty);
    RUN_TEST(test_version_components_are_consistent);
    RUN_TEST(test_version_matches_project_version);
    return UNITY_END();
}
