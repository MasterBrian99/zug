#include <string.h>

#include "unity.h"
#include "zug/bitboard.h"
#include "zug/format.h"
#include "zug/position.h"
#include "zug/types.h"

static const char *const STARTPOS_BOARD = "8 | r n b q k b n r\n"
                                          "7 | p p p p p p p p\n"
                                          "6 | . . . . . . . .\n"
                                          "5 | . . . . . . . .\n"
                                          "4 | . . . . . . . .\n"
                                          "3 | . . . . . . . .\n"
                                          "2 | P P P P P P P P\n"
                                          "1 | R N B Q K B N R\n"
                                          "   +---------------\n"
                                          "    a b c d e f g h\n";

static const char *const STARTPOS_STATUS = "Side to move:    white\n"
                                           "Castling rights: KQkq\n"
                                           "En passant:      -\n"
                                           "Halfmove clock:  0\n"
                                           "Fullmove number: 1\n";

void setUp(void) {}

void tearDown(void) {}

static void test_board_matches_golden_startpos(void)
{
    ZugPosition pos;
    char buf[ZUG_BOARD_STRING_SIZE];

    zug_position_startpos(&pos);
    TEST_ASSERT_EQUAL_INT((int)strlen(STARTPOS_BOARD),
                          zug_format_board(&pos, buf, sizeof(buf)));
    TEST_ASSERT_EQUAL_STRING(STARTPOS_BOARD, buf);
}

static void test_board_rejects_small_buffers(void)
{
    ZugPosition pos;
    char buf[ZUG_BOARD_STRING_SIZE];
    size_t required = strlen(STARTPOS_BOARD) + 1;

    zug_position_startpos(&pos);
    TEST_ASSERT_EQUAL_INT(-1, zug_format_board(&pos, buf, 1));
    TEST_ASSERT_EQUAL_INT(-1, zug_format_board(&pos, buf, 100));
    TEST_ASSERT_EQUAL_INT(-1, zug_format_board(&pos, buf, required - 1));
    TEST_ASSERT_EQUAL_INT((int)(required - 1),
                          zug_format_board(&pos, buf, required));
    TEST_ASSERT_EQUAL_STRING(STARTPOS_BOARD, buf);
}

static void test_board_rejects_null_arguments(void)
{
    ZugPosition pos;
    char buf[ZUG_BOARD_STRING_SIZE];

    zug_position_startpos(&pos);
    TEST_ASSERT_EQUAL_INT(-1, zug_format_board(NULL, buf, sizeof(buf)));
    TEST_ASSERT_EQUAL_INT(-1, zug_format_board(&pos, NULL, sizeof(buf)));
    TEST_ASSERT_EQUAL_INT(-1, zug_format_board(&pos, buf, 0));
}

static void test_board_renders_unknown_mailbox_entry_as_question_mark(void)
{
    ZugPosition pos;
    char buf[ZUG_BOARD_STRING_SIZE];
    static const char *const expected = "8 | r n b q k b n r\n"
                                        "7 | p p p p p p p p\n"
                                        "6 | . . . . . . . .\n"
                                        "5 | . . . . . . . .\n"
                                        "4 | . . . . ? . . .\n"
                                        "3 | . . . . . . . .\n"
                                        "2 | P P P P P P P P\n"
                                        "1 | R N B Q K B N R\n"
                                        "   +---------------\n"
                                        "    a b c d e f g h\n";

    zug_position_startpos(&pos);
    /* Deliberate corruption-injection test: an out-of-range mailbox
     * value must be rendered as '?'. */
    pos.mailbox[ZUG_SQUARE_E4] =
        (ZugPiece)42; // NOLINT(clang-analyzer-optin.core.EnumCastOutOfRange)
    TEST_ASSERT_EQUAL_INT((int)strlen(expected),
                          zug_format_board(&pos, buf, sizeof(buf)));
    TEST_ASSERT_EQUAL_STRING(expected, buf);
}

static void test_status_matches_golden_startpos(void)
{
    ZugPosition pos;
    char buf[ZUG_STATUS_STRING_SIZE];

    zug_position_startpos(&pos);
    TEST_ASSERT_EQUAL_INT((int)strlen(STARTPOS_STATUS),
                          zug_format_status(&pos, buf, sizeof(buf)));
    TEST_ASSERT_EQUAL_STRING(STARTPOS_STATUS, buf);
}

static void test_status_reflects_modified_fields(void)
{
    ZugPosition pos;
    char buf[ZUG_STATUS_STRING_SIZE];
    static const char *const expected = "Side to move:    black\n"
                                        "Castling rights: Kq\n"
                                        "En passant:      e3\n"
                                        "Halfmove clock:  12\n"
                                        "Fullmove number: 34\n";

    zug_position_startpos(&pos);
    pos.side_to_move = ZUG_BLACK;
    pos.castling_rights =
        (uint8_t)(ZUG_CASTLING_WHITE_KINGSIDE | ZUG_CASTLING_BLACK_QUEENSIDE);
    pos.en_passant_square = ZUG_SQUARE_E3;
    pos.halfmove_clock = 12;
    pos.fullmove_number = 34;
    TEST_ASSERT_EQUAL_INT((int)strlen(expected),
                          zug_format_status(&pos, buf, sizeof(buf)));
    TEST_ASSERT_EQUAL_STRING(expected, buf);
}

static void test_status_without_castling_rights_prints_dash(void)
{
    ZugPosition pos;
    char buf[ZUG_STATUS_STRING_SIZE];

    zug_position_startpos(&pos);
    pos.castling_rights = 0;
    TEST_ASSERT_TRUE(zug_format_status(&pos, buf, sizeof(buf)) >= 0);
    TEST_ASSERT_NOT_NULL(strstr(buf, "Castling rights: -\n"));
}

static void test_status_rejects_null_arguments(void)
{
    ZugPosition pos;
    char buf[ZUG_STATUS_STRING_SIZE];

    zug_position_startpos(&pos);
    TEST_ASSERT_EQUAL_INT(-1, zug_format_status(NULL, buf, sizeof(buf)));
    TEST_ASSERT_EQUAL_INT(-1, zug_format_status(&pos, NULL, sizeof(buf)));
    TEST_ASSERT_EQUAL_INT(-1, zug_format_status(&pos, buf, 0));
}

static void test_bitboard_matches_golden_white_startpos(void)
{
    char buf[ZUG_BOARD_STRING_SIZE];
    static const char *const expected = "8 | . . . . . . . .\n"
                                        "7 | . . . . . . . .\n"
                                        "6 | . . . . . . . .\n"
                                        "5 | . . . . . . . .\n"
                                        "4 | . . . . . . . .\n"
                                        "3 | . . . . . . . .\n"
                                        "2 | 1 1 1 1 1 1 1 1\n"
                                        "1 | 1 1 1 1 1 1 1 1\n"
                                        "   +---------------\n"
                                        "    a b c d e f g h\n";

    TEST_ASSERT_EQUAL_INT(
        (int)strlen(expected),
        zug_format_bitboard(0x000000000000FFFFULL, buf, sizeof(buf)));
    TEST_ASSERT_EQUAL_STRING(expected, buf);
}

static void test_bitboard_empty_and_full(void)
{
    char buf[ZUG_BOARD_STRING_SIZE];

    TEST_ASSERT_TRUE(zug_format_bitboard(0, buf, sizeof(buf)) >= 0);
    TEST_ASSERT_NOT_NULL(strstr(buf, "8 | . . . . . . . ."));
    TEST_ASSERT_NOT_NULL(strstr(buf, "1 | . . . . . . . ."));

    TEST_ASSERT_TRUE(zug_format_bitboard(~0ULL, buf, sizeof(buf)) >= 0);
    TEST_ASSERT_NOT_NULL(strstr(buf, "8 | 1 1 1 1 1 1 1 1"));
    TEST_ASSERT_NOT_NULL(strstr(buf, "1 | 1 1 1 1 1 1 1 1"));
    TEST_ASSERT_NULL(strstr(buf, "| ."));
}

static void test_bitboard_rejects_small_buffers(void)
{
    char buf[ZUG_BOARD_STRING_SIZE];

    TEST_ASSERT_EQUAL_INT(-1, zug_format_bitboard(0, buf, 10));
    TEST_ASSERT_EQUAL_INT(-1, zug_format_bitboard(0, NULL, sizeof(buf)));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_board_matches_golden_startpos);
    RUN_TEST(test_board_rejects_small_buffers);
    RUN_TEST(test_board_rejects_null_arguments);
    RUN_TEST(test_board_renders_unknown_mailbox_entry_as_question_mark);
    RUN_TEST(test_status_matches_golden_startpos);
    RUN_TEST(test_status_reflects_modified_fields);
    RUN_TEST(test_status_without_castling_rights_prints_dash);
    RUN_TEST(test_status_rejects_null_arguments);
    RUN_TEST(test_bitboard_matches_golden_white_startpos);
    RUN_TEST(test_bitboard_empty_and_full);
    RUN_TEST(test_bitboard_rejects_small_buffers);
    return UNITY_END();
}
