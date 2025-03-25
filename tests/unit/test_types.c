#include <string.h>

#include "unity.h"
#include "zug/types.h"

void setUp(void) {}

void tearDown(void) {}

static void test_square_layout_is_little_endian_rank_file(void)
{
    TEST_ASSERT_EQUAL_INT(0, ZUG_SQUARE_A1);
    TEST_ASSERT_EQUAL_INT(7, ZUG_SQUARE_H1);
    TEST_ASSERT_EQUAL_INT(8, ZUG_SQUARE_A2);
    TEST_ASSERT_EQUAL_INT(63, ZUG_SQUARE_H8);
    TEST_ASSERT_EQUAL_INT(64, ZUG_SQUARE_COUNT);
}

static void test_square_make_and_decompose_round_trip(void)
{
    for (int square = 0; square < ZUG_SQUARE_COUNT; ++square) {
        ZugSquare sq = (ZugSquare)square;
        ZugFile file = zug_square_file(sq);
        ZugRank rank = zug_square_rank(sq);

        TEST_ASSERT_EQUAL_INT(square, (int)rank * ZUG_FILE_COUNT + (int)file);
        TEST_ASSERT_EQUAL_INT(square, zug_square_make(file, rank));
    }
}

static void test_square_edge_squares(void)
{
    TEST_ASSERT_EQUAL_INT(ZUG_FILE_A, zug_square_file(ZUG_SQUARE_A1));
    TEST_ASSERT_EQUAL_INT(ZUG_RANK_1, zug_square_rank(ZUG_SQUARE_A1));
    TEST_ASSERT_EQUAL_INT(ZUG_FILE_H, zug_square_file(ZUG_SQUARE_H8));
    TEST_ASSERT_EQUAL_INT(ZUG_RANK_8, zug_square_rank(ZUG_SQUARE_H8));
    TEST_ASSERT_EQUAL_INT(ZUG_SQUARE_E4,
                          zug_square_make(ZUG_FILE_E, ZUG_RANK_4));
}

static void test_square_is_valid_boundaries(void)
{
    TEST_ASSERT_FALSE(zug_square_is_valid(-1));
    TEST_ASSERT_TRUE(zug_square_is_valid(0));
    TEST_ASSERT_TRUE(zug_square_is_valid(63));
    TEST_ASSERT_FALSE(zug_square_is_valid(64));
}

static void test_square_names(void)
{
    TEST_ASSERT_EQUAL_STRING("a1", zug_square_name(ZUG_SQUARE_A1));
    TEST_ASSERT_EQUAL_STRING("h1", zug_square_name(ZUG_SQUARE_H1));
    TEST_ASSERT_EQUAL_STRING("e4", zug_square_name(ZUG_SQUARE_E4));
    TEST_ASSERT_EQUAL_STRING("h8", zug_square_name(ZUG_SQUARE_H8));
    TEST_ASSERT_EQUAL_STRING("?", zug_square_name(ZUG_SQUARE_NONE));
    TEST_ASSERT_EQUAL_STRING("?", zug_square_name((ZugSquare)64));
}

static void test_square_from_name_round_trip(void)
{
    for (int square = 0; square < ZUG_SQUARE_COUNT; ++square) {
        ZugSquare sq = (ZugSquare)square;

        TEST_ASSERT_EQUAL_INT(sq, zug_square_from_name(zug_square_name(sq)));
    }
}

static void test_square_from_name_rejects_invalid(void)
{
    TEST_ASSERT_EQUAL_INT(ZUG_SQUARE_NONE, zug_square_from_name(NULL));
    TEST_ASSERT_EQUAL_INT(ZUG_SQUARE_NONE, zug_square_from_name(""));
    TEST_ASSERT_EQUAL_INT(ZUG_SQUARE_NONE, zug_square_from_name("a"));
    TEST_ASSERT_EQUAL_INT(ZUG_SQUARE_NONE, zug_square_from_name("a10"));
    TEST_ASSERT_EQUAL_INT(ZUG_SQUARE_NONE, zug_square_from_name("a9"));
    TEST_ASSERT_EQUAL_INT(ZUG_SQUARE_NONE, zug_square_from_name("i1"));
    TEST_ASSERT_EQUAL_INT(ZUG_SQUARE_NONE, zug_square_from_name("a0"));
    TEST_ASSERT_EQUAL_INT(ZUG_SQUARE_NONE, zug_square_from_name("A1"));
    TEST_ASSERT_EQUAL_INT(ZUG_SQUARE_NONE, zug_square_from_name("1a"));
}

static void test_piece_make_color_type_round_trip(void)
{
    for (int color = 0; color < ZUG_COLOR_COUNT; ++color) {
        for (int type = 0; type < ZUG_PIECE_TYPE_COUNT; ++type) {
            ZugPiece piece =
                zug_piece_make((ZugColor)color, (ZugPieceType)type);

            TEST_ASSERT_EQUAL_INT(color, zug_piece_color(piece));
            TEST_ASSERT_EQUAL_INT(type, zug_piece_type(piece));
        }
    }
    TEST_ASSERT_EQUAL_INT(ZUG_WHITE_PAWN, zug_piece_make(ZUG_WHITE, ZUG_PAWN));
    TEST_ASSERT_EQUAL_INT(ZUG_WHITE_KING, zug_piece_make(ZUG_WHITE, ZUG_KING));
    TEST_ASSERT_EQUAL_INT(ZUG_BLACK_PAWN, zug_piece_make(ZUG_BLACK, ZUG_PAWN));
    TEST_ASSERT_EQUAL_INT(ZUG_BLACK_KING, zug_piece_make(ZUG_BLACK, ZUG_KING));
    TEST_ASSERT_EQUAL_INT(12, ZUG_PIECE_COUNT);
}

static void test_color_chars_and_names(void)
{
    TEST_ASSERT_EQUAL_INT('w', zug_color_char(ZUG_WHITE));
    TEST_ASSERT_EQUAL_INT('b', zug_color_char(ZUG_BLACK));
    TEST_ASSERT_EQUAL_INT('?', zug_color_char(ZUG_COLOR_NONE));
    TEST_ASSERT_EQUAL_INT(ZUG_WHITE, zug_color_from_char('w'));
    TEST_ASSERT_EQUAL_INT(ZUG_BLACK, zug_color_from_char('b'));
    TEST_ASSERT_EQUAL_INT(ZUG_COLOR_NONE, zug_color_from_char('x'));
    TEST_ASSERT_EQUAL_INT(ZUG_COLOR_NONE, zug_color_from_char('W'));
    TEST_ASSERT_EQUAL_STRING("white", zug_color_name(ZUG_WHITE));
    TEST_ASSERT_EQUAL_STRING("black", zug_color_name(ZUG_BLACK));
    TEST_ASSERT_EQUAL_STRING("?", zug_color_name(ZUG_COLOR_NONE));
}

static void test_piece_type_chars_and_names(void)
{
    static const char expected_chars[ZUG_PIECE_TYPE_COUNT] = {
        'p', 'n', 'b', 'r', 'q', 'k',
    };
    static const char *const expected_names[ZUG_PIECE_TYPE_COUNT] = {
        "pawn", "knight", "bishop", "rook", "queen", "king",
    };

    for (int type = 0; type < ZUG_PIECE_TYPE_COUNT; ++type) {
        TEST_ASSERT_EQUAL_INT(expected_chars[type],
                              zug_piece_type_char((ZugPieceType)type));
        TEST_ASSERT_EQUAL_INT(type,
                              zug_piece_type_from_char(expected_chars[type]));
        TEST_ASSERT_EQUAL_STRING(expected_names[type],
                                 zug_piece_type_name((ZugPieceType)type));
    }
    TEST_ASSERT_EQUAL_INT('?', zug_piece_type_char(ZUG_PIECE_TYPE_NONE));
    TEST_ASSERT_EQUAL_INT(ZUG_PIECE_TYPE_NONE, zug_piece_type_from_char('P'));
    TEST_ASSERT_EQUAL_INT(ZUG_PIECE_TYPE_NONE, zug_piece_type_from_char('x'));
    TEST_ASSERT_EQUAL_STRING("?", zug_piece_type_name(ZUG_PIECE_TYPE_NONE));
}

static void test_piece_chars_round_trip(void)
{
    static const char expected_chars[ZUG_PIECE_COUNT] = {
        'P', 'N', 'B', 'R', 'Q', 'K', 'p', 'n', 'b', 'r', 'q', 'k',
    };

    for (int piece = 0; piece < ZUG_PIECE_COUNT; ++piece) {
        TEST_ASSERT_EQUAL_INT(expected_chars[piece],
                              zug_piece_char((ZugPiece)piece));
        TEST_ASSERT_EQUAL_INT(piece,
                              zug_piece_from_char(expected_chars[piece]));
    }
    TEST_ASSERT_EQUAL_INT('?', zug_piece_char(ZUG_PIECE_NONE));
    TEST_ASSERT_EQUAL_INT(ZUG_PIECE_NONE, zug_piece_from_char('x'));
    TEST_ASSERT_EQUAL_INT(ZUG_PIECE_NONE, zug_piece_from_char('1'));
    TEST_ASSERT_EQUAL_INT(ZUG_PIECE_NONE, zug_piece_from_char('\0'));
}

static void test_piece_char_case_encodes_color(void)
{
    TEST_ASSERT_EQUAL_INT(ZUG_WHITE, zug_piece_color(zug_piece_from_char('P')));
    TEST_ASSERT_EQUAL_INT(ZUG_BLACK, zug_piece_color(zug_piece_from_char('p')));
    TEST_ASSERT_EQUAL_INT(ZUG_KING, zug_piece_type(zug_piece_from_char('K')));
    TEST_ASSERT_EQUAL_INT(ZUG_KING, zug_piece_type(zug_piece_from_char('k')));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_square_layout_is_little_endian_rank_file);
    RUN_TEST(test_square_make_and_decompose_round_trip);
    RUN_TEST(test_square_edge_squares);
    RUN_TEST(test_square_is_valid_boundaries);
    RUN_TEST(test_square_names);
    RUN_TEST(test_square_from_name_round_trip);
    RUN_TEST(test_square_from_name_rejects_invalid);
    RUN_TEST(test_piece_make_color_type_round_trip);
    RUN_TEST(test_color_chars_and_names);
    RUN_TEST(test_piece_type_chars_and_names);
    RUN_TEST(test_piece_chars_round_trip);
    RUN_TEST(test_piece_char_case_encodes_color);
    return UNITY_END();
}
