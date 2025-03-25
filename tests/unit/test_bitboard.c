#include "unity.h"
#include "zug/bitboard.h"
#include "zug/types.h"

void setUp(void) {}

void tearDown(void) {}

static void test_square_bit_at_extremes_and_everywhere(void)
{
    TEST_ASSERT_EQUAL_HEX64(0x0000000000000001ULL,
                            zug_bb_square(ZUG_SQUARE_A1));
    TEST_ASSERT_EQUAL_HEX64(0x8000000000000000ULL,
                            zug_bb_square(ZUG_SQUARE_H8));
    for (int square = 0; square < ZUG_SQUARE_COUNT; ++square) {
        TEST_ASSERT_EQUAL_HEX64(1ULL << square,
                                zug_bb_square((ZugSquare)square));
    }
}

static void test_set_test_clear_round_trip(void)
{
    ZugBitboard bb = 0;

    for (int square = 0; square < ZUG_SQUARE_COUNT; ++square) {
        bb = zug_bb_set(bb, (ZugSquare)square);
        TEST_ASSERT_TRUE(zug_bb_test(bb, (ZugSquare)square));
    }
    TEST_ASSERT_EQUAL_HEX64(~0ULL, bb);
    TEST_ASSERT_EQUAL_INT(64, zug_bb_popcount(bb));

    for (int square = 0; square < ZUG_SQUARE_COUNT; ++square) {
        bb = zug_bb_clear(bb, (ZugSquare)square);
        TEST_ASSERT_FALSE(zug_bb_test(bb, (ZugSquare)square));
    }
    TEST_ASSERT_EQUAL_HEX64(0, bb);
}

static void test_set_and_clear_are_idempotent(void)
{
    ZugBitboard bb = zug_bb_set(0, ZUG_SQUARE_E4);

    TEST_ASSERT_EQUAL_HEX64(bb, zug_bb_set(bb, ZUG_SQUARE_E4));
    bb = zug_bb_clear(bb, ZUG_SQUARE_E4);
    TEST_ASSERT_EQUAL_HEX64(0, bb);
    TEST_ASSERT_EQUAL_HEX64(0, zug_bb_clear(bb, ZUG_SQUARE_E4));
}

static void test_popcount_known_values(void)
{
    TEST_ASSERT_EQUAL_INT(0, zug_bb_popcount(0));
    TEST_ASSERT_EQUAL_INT(1, zug_bb_popcount(1));
    TEST_ASSERT_EQUAL_INT(1, zug_bb_popcount(0x8000000000000000ULL));
    TEST_ASSERT_EQUAL_INT(8, zug_bb_popcount(0xFF));
    TEST_ASSERT_EQUAL_INT(32, zug_bb_popcount(0xAAAAAAAAAAAAAAAAULL));
    TEST_ASSERT_EQUAL_INT(64, zug_bb_popcount(~0ULL));
}

static void test_lsb_known_values(void)
{
    TEST_ASSERT_EQUAL_INT(ZUG_SQUARE_NONE, zug_bb_lsb(0));
    TEST_ASSERT_EQUAL_INT(ZUG_SQUARE_A1, zug_bb_lsb(1));
    TEST_ASSERT_EQUAL_INT(ZUG_SQUARE_D1, zug_bb_lsb(0x8));
    TEST_ASSERT_EQUAL_INT(ZUG_SQUARE_H8, zug_bb_lsb(0x8000000000000000ULL));
    TEST_ASSERT_EQUAL_INT(32, zug_bb_lsb(0xFFFFFFFF00000000ULL));
    TEST_ASSERT_EQUAL_INT(ZUG_SQUARE_A1, zug_bb_lsb(~0ULL));
}

static void test_pop_lsb_iterates_in_order(void)
{
    ZugBitboard bb = zug_bb_file_mask(ZUG_FILE_A);

    for (int rank = 0; rank < ZUG_RANK_COUNT; ++rank) {
        ZugSquare square = zug_bb_pop_lsb(&bb);

        TEST_ASSERT_EQUAL_INT(zug_square_make(ZUG_FILE_A, (ZugRank)rank),
                              square);
    }
    TEST_ASSERT_EQUAL_HEX64(0, bb);
    TEST_ASSERT_EQUAL_INT(ZUG_SQUARE_NONE, zug_bb_pop_lsb(&bb));
    TEST_ASSERT_EQUAL_HEX64(0, bb);
}

static void test_pop_lsb_visits_every_square_exactly_once(void)
{
    ZugBitboard bb = ~0ULL;
    bool seen[ZUG_SQUARE_COUNT] = {false};
    int count = 0;

    while (bb != 0) {
        ZugSquare square = zug_bb_pop_lsb(&bb);

        TEST_ASSERT_TRUE(zug_square_is_valid(square));
        TEST_ASSERT_FALSE(seen[square]);
        seen[square] = true;
        ++count;
    }
    TEST_ASSERT_EQUAL_INT(64, count);
}

static void test_file_masks(void)
{
    TEST_ASSERT_EQUAL_HEX64(0x0101010101010101ULL,
                            zug_bb_file_mask(ZUG_FILE_A));
    TEST_ASSERT_EQUAL_HEX64(0x8080808080808080ULL,
                            zug_bb_file_mask(ZUG_FILE_H));
    for (int file = 0; file < ZUG_FILE_COUNT; ++file) {
        ZugBitboard mask = zug_bb_file_mask((ZugFile)file);

        TEST_ASSERT_EQUAL_INT(8, zug_bb_popcount(mask));
        for (int rank = 0; rank < ZUG_RANK_COUNT; ++rank) {
            TEST_ASSERT_TRUE(zug_bb_test(
                mask, zug_square_make((ZugFile)file, (ZugRank)rank)));
        }
    }
}

static void test_rank_masks(void)
{
    TEST_ASSERT_EQUAL_HEX64(0x00000000000000FFULL,
                            zug_bb_rank_mask(ZUG_RANK_1));
    TEST_ASSERT_EQUAL_HEX64(0xFF00000000000000ULL,
                            zug_bb_rank_mask(ZUG_RANK_8));
    for (int rank = 0; rank < ZUG_RANK_COUNT; ++rank) {
        ZugBitboard mask = zug_bb_rank_mask((ZugRank)rank);

        TEST_ASSERT_EQUAL_INT(8, zug_bb_popcount(mask));
        TEST_ASSERT_EQUAL_HEX64(0xFFULL << (rank * 8), mask);
        for (int file = 0; file < ZUG_FILE_COUNT; ++file) {
            TEST_ASSERT_TRUE(zug_bb_test(
                mask, zug_square_make((ZugFile)file, (ZugRank)rank)));
        }
    }
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_square_bit_at_extremes_and_everywhere);
    RUN_TEST(test_set_test_clear_round_trip);
    RUN_TEST(test_set_and_clear_are_idempotent);
    RUN_TEST(test_popcount_known_values);
    RUN_TEST(test_lsb_known_values);
    RUN_TEST(test_pop_lsb_iterates_in_order);
    RUN_TEST(test_pop_lsb_visits_every_square_exactly_once);
    RUN_TEST(test_file_masks);
    RUN_TEST(test_rank_masks);
    return UNITY_END();
}
