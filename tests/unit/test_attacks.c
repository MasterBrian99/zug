#include <stdbool.h>
#include <stddef.h>

#include "unity.h"
#include "zug/attacks.h"
#include "zug/bitboard.h"
#include "zug/fen.h"
#include "zug/position.h"
#include "zug/types.h"

#define COUNT_OF(array) (sizeof(array) / sizeof((array)[0]))


static int int_abs(int value)
{
    return value < 0 ? -value : value;
}


static ZugBitboard bb_from_squares(const ZugSquare *squares, size_t count)
{
    ZugBitboard bb = 0;

    for (size_t i = 0; i < count; ++i) {
        bb = zug_bb_set(bb, squares[i]);
    }
    return bb;
}


void setUp(void) {}

void tearDown(void) {}




static void test_knight_properties_all_squares(void)
{
    for (int square = 0; square < ZUG_SQUARE_COUNT; ++square) {
        ZugBitboard attacks = zug_attacks_knight((ZugSquare)square);
        int popcount = zug_bb_popcount(attacks);

        TEST_ASSERT_FALSE_MESSAGE(zug_bb_test(attacks, (ZugSquare)square),
                                  zug_square_name((ZugSquare)square));
        TEST_ASSERT_TRUE_MESSAGE(popcount == 2 || popcount == 3 ||
                                     popcount == 4 || popcount == 6 ||
                                     popcount == 8,
                                 zug_square_name((ZugSquare)square));
    }
    TEST_ASSERT_EQUAL_INT(2,
                          zug_bb_popcount(zug_attacks_knight(ZUG_SQUARE_A1)));
    TEST_ASSERT_EQUAL_INT(2,
                          zug_bb_popcount(zug_attacks_knight(ZUG_SQUARE_H1)));
    TEST_ASSERT_EQUAL_INT(2,
                          zug_bb_popcount(zug_attacks_knight(ZUG_SQUARE_A8)));
    TEST_ASSERT_EQUAL_INT(2,
                          zug_bb_popcount(zug_attacks_knight(ZUG_SQUARE_H8)));
}


static void test_king_properties_all_squares(void)
{
    for (int square = 0; square < ZUG_SQUARE_COUNT; ++square) {
        ZugBitboard attacks = zug_attacks_king((ZugSquare)square);
        int popcount = zug_bb_popcount(attacks);

        TEST_ASSERT_FALSE_MESSAGE(zug_bb_test(attacks, (ZugSquare)square),
                                  zug_square_name((ZugSquare)square));
        TEST_ASSERT_TRUE_MESSAGE(popcount == 3 || popcount == 5 ||
                                     popcount == 8,
                                 zug_square_name((ZugSquare)square));
    }
    TEST_ASSERT_EQUAL_INT(3, zug_bb_popcount(zug_attacks_king(ZUG_SQUARE_A1)));
    TEST_ASSERT_EQUAL_INT(3, zug_bb_popcount(zug_attacks_king(ZUG_SQUARE_H8)));
    TEST_ASSERT_EQUAL_INT(5, zug_bb_popcount(zug_attacks_king(ZUG_SQUARE_E1)));
    TEST_ASSERT_EQUAL_INT(5, zug_bb_popcount(zug_attacks_king(ZUG_SQUARE_A4)));
    TEST_ASSERT_EQUAL_INT(8, zug_bb_popcount(zug_attacks_king(ZUG_SQUARE_E4)));
}


/* Geometric oracle: every pawn attack square is exactly one rank
 * forward (white) or backward (black) and one file sideways, and every
 * such square that is on the board is present. */
static void test_pawn_properties_all_squares(void)
{
    for (int square = 0; square < ZUG_SQUARE_COUNT; ++square) {
        for (int color = 0; color < ZUG_COLOR_COUNT; ++color) {
            ZugBitboard attacks =
                zug_attacks_pawn((ZugColor)color, (ZugSquare)square);
            int file = (int)zug_square_file((ZugSquare)square);
            int rank = (int)zug_square_rank((ZugSquare)square);
            int target_rank = (color == ZUG_WHITE) ? rank + 1 : rank - 1;
            int expected_popcount = 0;
            int popcount = zug_bb_popcount(attacks);

            TEST_ASSERT_TRUE_MESSAGE(popcount >= 0 && popcount <= 2,
                                     zug_square_name((ZugSquare)square));
            TEST_ASSERT_FALSE_MESSAGE(zug_bb_test(attacks, (ZugSquare)square),
                                      zug_square_name((ZugSquare)square));
            if (target_rank < ZUG_RANK_1 || target_rank >= ZUG_RANK_COUNT) {
                TEST_ASSERT_EQUAL_HEX64_MESSAGE(
                    0, attacks, zug_square_name((ZugSquare)square));
                continue;
            }
            for (int file_delta = -1; file_delta <= 1; file_delta += 2) {
                int target_file = file + file_delta;

                if (target_file < ZUG_FILE_A || target_file >= ZUG_FILE_COUNT) {
                    continue;
                }
                TEST_ASSERT_TRUE_MESSAGE(
                    zug_bb_test(attacks, zug_square_make((ZugFile)target_file,
                                                         (ZugRank)target_rank)),
                    zug_square_name((ZugSquare)square));
                ++expected_popcount;
            }
            TEST_ASSERT_EQUAL_INT_MESSAGE(expected_popcount, popcount,
                                          zug_square_name((ZugSquare)square));
        }
    }
}

static void test_rook_empty_board_e4(void)
{
    ZugBitboard expected = 0;
    ZugBitboard attacks = zug_attacks_rook(ZUG_SQUARE_E4, 0);

    for (int square = 0; square < ZUG_SQUARE_COUNT; ++square) {
        if (zug_square_file((ZugSquare)square) == ZUG_FILE_E ||
            zug_square_rank((ZugSquare)square) == ZUG_RANK_4) {
            expected = zug_bb_set(expected, (ZugSquare)square);
        }
    }
    expected = zug_bb_clear(expected, ZUG_SQUARE_E4);

    TEST_ASSERT_EQUAL_HEX64(expected, attacks);
    TEST_ASSERT_EQUAL_INT(14, zug_bb_popcount(attacks));
}

static void test_rook_blocker_is_inclusive(void)
{
    ZugBitboard occupied = zug_bb_square(ZUG_SQUARE_A4);
    ZugBitboard attacks = zug_attacks_rook(ZUG_SQUARE_A1, occupied);
    ZugBitboard expected = 0;
    const ZugSquare file_ray[] = {ZUG_SQUARE_A2, ZUG_SQUARE_A3, ZUG_SQUARE_A4};

    expected = bb_from_squares(file_ray, COUNT_OF(file_ray));
    for (int file = ZUG_FILE_B; file < ZUG_FILE_COUNT; ++file) {
        expected =
            zug_bb_set(expected, zug_square_make((ZugFile)file, ZUG_RANK_1));
    }

    TEST_ASSERT_EQUAL_HEX64(expected, attacks);
    TEST_ASSERT_TRUE(zug_bb_test(attacks, ZUG_SQUARE_A4));
    TEST_ASSERT_FALSE(zug_bb_test(attacks, ZUG_SQUARE_A5));
    TEST_ASSERT_FALSE(zug_bb_test(attacks, ZUG_SQUARE_A6));
    TEST_ASSERT_FALSE(zug_bb_test(attacks, ZUG_SQUARE_A7));
    TEST_ASSERT_FALSE(zug_bb_test(attacks, ZUG_SQUARE_A8));
}

static void test_rook_edge_blocker_reaches_edge(void)
{
    ZugBitboard occupied = zug_bb_square(ZUG_SQUARE_H1);
    ZugBitboard attacks = zug_attacks_rook(ZUG_SQUARE_A1, occupied);
    ZugBitboard expected = 0;

    for (int file = ZUG_FILE_B; file < ZUG_FILE_COUNT; ++file) {
        expected =
            zug_bb_set(expected, zug_square_make((ZugFile)file, ZUG_RANK_1));
    }
    for (int rank = ZUG_RANK_2; rank < ZUG_RANK_COUNT; ++rank) {
        expected =
            zug_bb_set(expected, zug_square_make(ZUG_FILE_A, (ZugRank)rank));
    }

    TEST_ASSERT_EQUAL_HEX64(expected, attacks);
    TEST_ASSERT_TRUE(zug_bb_test(attacks, ZUG_SQUARE_H1));
    TEST_ASSERT_EQUAL_INT(14, zug_bb_popcount(attacks));
}

static void test_bishop_empty_board_e4(void)
{
    ZugBitboard expected = 0;
    ZugBitboard attacks = zug_attacks_bishop(ZUG_SQUARE_E4, 0);
    int origin_file = (int)zug_square_file(ZUG_SQUARE_E4);
    int origin_rank = (int)zug_square_rank(ZUG_SQUARE_E4);

    for (int square = 0; square < ZUG_SQUARE_COUNT; ++square) {
        int file_distance =
            int_abs((int)zug_square_file((ZugSquare)square) - origin_file);
        int rank_distance =
            int_abs((int)zug_square_rank((ZugSquare)square) - origin_rank);

        if (file_distance == rank_distance && file_distance != 0) {
            expected = zug_bb_set(expected, (ZugSquare)square);
        }
    }

    TEST_ASSERT_EQUAL_HEX64(expected, attacks);
    TEST_ASSERT_EQUAL_INT(13, zug_bb_popcount(attacks));
}

static void test_bishop_empty_board_a1(void)
{
    const ZugSquare expected_squares[] = {
        ZUG_SQUARE_B2, ZUG_SQUARE_C3, ZUG_SQUARE_D4, ZUG_SQUARE_E5,
        ZUG_SQUARE_F6, ZUG_SQUARE_G7, ZUG_SQUARE_H8,
    };

    TEST_ASSERT_EQUAL_HEX64(
        bb_from_squares(expected_squares, COUNT_OF(expected_squares)),
        zug_attacks_bishop(ZUG_SQUARE_A1, 0));
}

static void test_bishop_blocker_is_inclusive(void)
{
    ZugBitboard occupied = zug_bb_square(ZUG_SQUARE_G6);
    ZugBitboard attacks = zug_attacks_bishop(ZUG_SQUARE_E4, occupied);
    const ZugSquare expected_squares[] = {
        ZUG_SQUARE_F5, ZUG_SQUARE_G6, ZUG_SQUARE_D5, ZUG_SQUARE_C6,
        ZUG_SQUARE_B7, ZUG_SQUARE_A8, ZUG_SQUARE_D3, ZUG_SQUARE_C2,
        ZUG_SQUARE_B1, ZUG_SQUARE_F3, ZUG_SQUARE_G2, ZUG_SQUARE_H1,
    };

    TEST_ASSERT_EQUAL_HEX64(
        bb_from_squares(expected_squares, COUNT_OF(expected_squares)), attacks);
    TEST_ASSERT_TRUE(zug_bb_test(attacks, ZUG_SQUARE_G6));
    TEST_ASSERT_FALSE(zug_bb_test(attacks, ZUG_SQUARE_H7));
}


static void test_queen_empty_board_e4(void)
{
    ZugBitboard expected = zug_attacks_bishop(ZUG_SQUARE_E4, 0) |
                           zug_attacks_rook(ZUG_SQUARE_E4, 0);
    ZugBitboard attacks = zug_attacks_queen(ZUG_SQUARE_E4, 0);

    TEST_ASSERT_EQUAL_HEX64(expected, attacks);
    TEST_ASSERT_EQUAL_INT(27, zug_bb_popcount(attacks));
}

static void test_queen_full_board_center_attacks_neighbors_only(void)
{
    ZugBitboard attacks = zug_attacks_queen(ZUG_SQUARE_E4, ~(ZugBitboard)0);

    TEST_ASSERT_EQUAL_HEX64(zug_attacks_king(ZUG_SQUARE_E4), attacks);
    TEST_ASSERT_EQUAL_INT(8, zug_bb_popcount(attacks));
}







int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_knight_properties_all_squares);
    RUN_TEST(test_king_properties_all_squares);
    RUN_TEST(test_pawn_properties_all_squares);
    RUN_TEST(test_rook_empty_board_e4);
    RUN_TEST(test_rook_blocker_is_inclusive);
    RUN_TEST(test_rook_edge_blocker_reaches_edge);
    RUN_TEST(test_bishop_empty_board_e4);
    RUN_TEST(test_bishop_empty_board_a1);
    RUN_TEST(test_bishop_blocker_is_inclusive);
    RUN_TEST(test_queen_empty_board_e4);
    RUN_TEST(test_queen_full_board_center_attacks_neighbors_only);
    return UNITY_END();
}
