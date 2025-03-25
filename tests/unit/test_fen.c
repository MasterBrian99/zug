#include <limits.h>
#include <stddef.h>
#include <string.h>

#include "unity.h"
#include "zug/fen.h"
#include "zug/position.h"
#include "zug/types.h"

static const char *const STARTPOS_FEN =
    "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";
static const char *const KIWI_FEN =
    "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1";
static const char *const BLACK_TO_MOVE_FEN =
    "rnbqkbnr/pppppppp/8/8/4P3/8/PPPP1PPP/RNBQKBNR b KQkq e3 0 1";
static const char *const PARTIAL_CASTLING_FEN =
    "r3k2r/8/8/8/8/8/8/R3K2R w Kq - 0 1";
static const char *const EP_RANK_SIX_FEN =
    "rnbqkbnr/ppp1pppp/8/3pP3/8/8/PPPP1PPP/RNBQKBNR w KQkq d6 0 3";
static const char *const NO_CASTLING_FEN = "8/8/8/8/8/8/8/4K2k w - - 0 1";
static const char *const COUNTERS_FEN = "4k3/8/8/8/8/8/8/4K3 w - - 42 137";
static const char *const SINGLE_PIECE_FEN = "k7/8/8/8/8/8/8/7K w - - 0 1";

void setUp(void) {}

void tearDown(void) {}

/* Field-by-field comparison; never memcmp the struct (padding). */
static void assert_positions_equal(const ZugPosition *expected,
                                   const ZugPosition *actual)
{
    for (int square = 0; square < ZUG_SQUARE_COUNT; ++square) {
        TEST_ASSERT_EQUAL_INT(expected->mailbox[square],
                              actual->mailbox[square]);
    }
    for (int type = 0; type < ZUG_PIECE_TYPE_COUNT; ++type) {
        TEST_ASSERT_EQUAL_HEX64(expected->pieces[type], actual->pieces[type]);
    }
    for (int color = 0; color < ZUG_COLOR_COUNT; ++color) {
        TEST_ASSERT_EQUAL_HEX64(expected->colors[color], actual->colors[color]);
    }
    TEST_ASSERT_EQUAL_HEX64(expected->occupancy, actual->occupancy);
    TEST_ASSERT_EQUAL_INT(expected->side_to_move, actual->side_to_move);
    TEST_ASSERT_EQUAL_UINT8(expected->castling_rights, actual->castling_rights);
    TEST_ASSERT_EQUAL_INT(expected->en_passant_square,
                          actual->en_passant_square);
    TEST_ASSERT_EQUAL_INT(expected->halfmove_clock, actual->halfmove_clock);
    TEST_ASSERT_EQUAL_INT(expected->fullmove_number, actual->fullmove_number);
}

static void expect_parse_ok(const char *fen, ZugPosition *pos)
{
    ZugFenError error = ZUG_FEN_OK;

    TEST_ASSERT_TRUE_MESSAGE(zug_fen_parse(fen, pos, &error), fen);
    TEST_ASSERT_EQUAL_INT_MESSAGE(ZUG_FEN_OK, error, fen);
}

static void expect_fen_error(const char *fen, ZugFenError expected)
{
    ZugPosition pos;
    ZugFenError error = ZUG_FEN_OK;

    TEST_ASSERT_FALSE_MESSAGE(zug_fen_parse(fen, &pos, &error), fen);
    TEST_ASSERT_EQUAL_INT_MESSAGE(expected, error, fen);
}

/* Exact round trip: format(parse(s)) == s. */
static void expect_round_trip(const char *fen)
{
    ZugPosition pos;
    char out[ZUG_FEN_STRING_SIZE];
    int written;

    expect_parse_ok(fen, &pos);
    written = zug_fen_format(&pos, out, sizeof(out));
    TEST_ASSERT_EQUAL_INT_MESSAGE((int)strlen(fen), written, fen);
    TEST_ASSERT_EQUAL_STRING_MESSAGE(fen, out, fen);
}

static void test_parse_startpos_matches_startpos(void)
{
    ZugPosition parsed;
    ZugPosition startpos;

    expect_parse_ok(STARTPOS_FEN, &parsed);
    zug_position_startpos(&startpos);
    assert_positions_equal(&startpos, &parsed);
}

static void test_format_startpos_golden(void)
{
    ZugPosition pos;
    char out[ZUG_FEN_STRING_SIZE];

    zug_position_startpos(&pos);
    TEST_ASSERT_EQUAL_INT((int)strlen(STARTPOS_FEN),
                          zug_fen_format(&pos, out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING(STARTPOS_FEN, out);
}

static void test_round_trips(void)
{
    expect_round_trip(STARTPOS_FEN);
    expect_round_trip(BLACK_TO_MOVE_FEN);
    expect_round_trip(PARTIAL_CASTLING_FEN);
    expect_round_trip(EP_RANK_SIX_FEN);
    expect_round_trip(NO_CASTLING_FEN);
    expect_round_trip(COUNTERS_FEN);
    expect_round_trip(SINGLE_PIECE_FEN);
    expect_round_trip(KIWI_FEN);
    expect_round_trip("4k3/8/8/8/8/8/8/4K3 w - - 2147483647 2147483647");
}

static void test_kiwipete_fields(void)
{
    ZugPosition pos;

    expect_parse_ok(KIWI_FEN, &pos);

    TEST_ASSERT_EQUAL_INT(ZUG_WHITE, pos.side_to_move);
    TEST_ASSERT_EQUAL_UINT8(ZUG_CASTLING_ALL, pos.castling_rights);
    TEST_ASSERT_EQUAL_INT(ZUG_SQUARE_NONE, pos.en_passant_square);
    TEST_ASSERT_EQUAL_INT(0, pos.halfmove_clock);
    TEST_ASSERT_EQUAL_INT(1, pos.fullmove_number);

    TEST_ASSERT_EQUAL_INT(ZUG_BLACK_ROOK, pos.mailbox[ZUG_SQUARE_A8]);
    TEST_ASSERT_EQUAL_INT(ZUG_BLACK_KING, pos.mailbox[ZUG_SQUARE_E8]);
    TEST_ASSERT_EQUAL_INT(ZUG_BLACK_ROOK, pos.mailbox[ZUG_SQUARE_H8]);
    TEST_ASSERT_EQUAL_INT(ZUG_BLACK_PAWN, pos.mailbox[ZUG_SQUARE_D7]);
    TEST_ASSERT_EQUAL_INT(ZUG_BLACK_PAWN, pos.mailbox[ZUG_SQUARE_G6]);
    TEST_ASSERT_EQUAL_INT(ZUG_WHITE_PAWN, pos.mailbox[ZUG_SQUARE_D5]);
    TEST_ASSERT_EQUAL_INT(ZUG_WHITE_KNIGHT, pos.mailbox[ZUG_SQUARE_E5]);
    TEST_ASSERT_EQUAL_INT(ZUG_BLACK_PAWN, pos.mailbox[ZUG_SQUARE_B4]);
    TEST_ASSERT_EQUAL_INT(ZUG_WHITE_PAWN, pos.mailbox[ZUG_SQUARE_E4]);
    TEST_ASSERT_EQUAL_INT(ZUG_WHITE_KNIGHT, pos.mailbox[ZUG_SQUARE_C3]);
    TEST_ASSERT_EQUAL_INT(ZUG_WHITE_QUEEN, pos.mailbox[ZUG_SQUARE_F3]);
    TEST_ASSERT_EQUAL_INT(ZUG_BLACK_PAWN, pos.mailbox[ZUG_SQUARE_H3]);
    TEST_ASSERT_EQUAL_INT(ZUG_WHITE_KING, pos.mailbox[ZUG_SQUARE_E1]);
    TEST_ASSERT_EQUAL_INT(ZUG_PIECE_NONE, pos.mailbox[ZUG_SQUARE_B7]);
    TEST_ASSERT_EQUAL_INT(32, zug_bb_popcount(pos.occupancy));
}

static void test_parse_counters_max_int(void)
{
    ZugPosition pos;

    expect_parse_ok("4k3/8/8/8/8/8/8/4K3 w - - 2147483647 2147483647", &pos);
    TEST_ASSERT_EQUAL_INT(INT_MAX, pos.halfmove_clock);
    TEST_ASSERT_EQUAL_INT(INT_MAX, pos.fullmove_number);
}

static void test_parse_all_empty_ranks(void)
{
    ZugPosition pos;

    expect_parse_ok(NO_CASTLING_FEN, &pos);
    TEST_ASSERT_EQUAL_HEX64(zug_bb_square(ZUG_SQUARE_E1) |
                                zug_bb_square(ZUG_SQUARE_H1),
                            pos.occupancy);
    TEST_ASSERT_EQUAL_INT(ZUG_WHITE_KING, pos.mailbox[ZUG_SQUARE_E1]);
    TEST_ASSERT_EQUAL_INT(ZUG_BLACK_KING, pos.mailbox[ZUG_SQUARE_H1]);
    TEST_ASSERT_EQUAL_INT(ZUG_PIECE_NONE, pos.mailbox[ZUG_SQUARE_E4]);
}

static void test_parse_null_input(void)
{
    ZugPosition pos;
    ZugFenError error = ZUG_FEN_OK;

    TEST_ASSERT_FALSE(zug_fen_parse(NULL, &pos, &error));
    TEST_ASSERT_EQUAL_INT(ZUG_FEN_ERR_NULL_OR_EMPTY, error);
}

static void test_reject_empty_and_whitespace_only(void)
{
    expect_fen_error("", ZUG_FEN_ERR_NULL_OR_EMPTY);
    expect_fen_error("   ", ZUG_FEN_ERR_NULL_OR_EMPTY);
    expect_fen_error(" \t\n ", ZUG_FEN_ERR_NULL_OR_EMPTY);
}

static void test_reject_field_count(void)
{
    /* Five fields (a missing fullmove is a field-count violation under
     * the strict six-field grammar). */
    expect_fen_error("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0",
                     ZUG_FEN_ERR_FIELD_COUNT);
    /* Seven fields. */
    expect_fen_error(
        "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1 2",
        ZUG_FEN_ERR_FIELD_COUNT);
    /* Double space (an empty side-to-move field is a spacing
     * violation). */
    expect_fen_error(
        "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR  w KQkq - 0 1",
        ZUG_FEN_ERR_FIELD_COUNT);
    /* Leading space. */
    expect_fen_error(
        " rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1",
        ZUG_FEN_ERR_FIELD_COUNT);
    /* Trailing space. */
    expect_fen_error(
        "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1 ",
        ZUG_FEN_ERR_FIELD_COUNT);
}

static void test_reject_placement(void)
{
    /* Seven ranks. */
    expect_fen_error("8/8/8/8/8/8/8 w - - 0 1", ZUG_FEN_ERR_PLACEMENT);
    /* Nine ranks. */
    expect_fen_error("8/8/8/8/8/8/8/8/8 w - - 0 1", ZUG_FEN_ERR_PLACEMENT);
    /* Rank summing to seven squares. */
    expect_fen_error("6k/8/8/8/8/8/8/4K3 w - - 0 1", ZUG_FEN_ERR_PLACEMENT);
    /* Rank summing to nine squares. */
    expect_fen_error("p8/8/8/8/8/8/8/4K2k w - - 0 1", ZUG_FEN_ERR_PLACEMENT);
    /* Digit 9. */
    expect_fen_error("9/8/8/8/8/8/8/4K2k w - - 0 1", ZUG_FEN_ERR_PLACEMENT);
    /* Digit 0. */
    expect_fen_error("8/8/8/8/8/8/8/4K20 w - - 0 1", ZUG_FEN_ERR_PLACEMENT);
    /* Adjacent digit runs. */
    expect_fen_error("44/8/8/8/8/8/8/4K2k w - - 0 1", ZUG_FEN_ERR_PLACEMENT);
    /* Illegal piece characters. */
    expect_fen_error("8/8/8/8/8/8/8/4K2x w - - 0 1", ZUG_FEN_ERR_PLACEMENT);
    expect_fen_error("W7/8/8/8/8/8/8/4K2k w - - 0 1", ZUG_FEN_ERR_PLACEMENT);
}

static void test_reject_side_to_move(void)
{
    expect_fen_error("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR x KQkq - 0 1",
                     ZUG_FEN_ERR_SIDE_TO_MOVE);
    expect_fen_error("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR W KQkq - 0 1",
                     ZUG_FEN_ERR_SIDE_TO_MOVE);
    expect_fen_error(
        "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR wb KQkq - 0 1",
        ZUG_FEN_ERR_SIDE_TO_MOVE);
}

static void test_reject_castling(void)
{
    expect_fen_error("8/8/8/8/8/8/8/4K2k w KQkqX - 0 1", ZUG_FEN_ERR_CASTLING);
    expect_fen_error("8/8/8/8/8/8/8/4K2k w KK - 0 1", ZUG_FEN_ERR_CASTLING);
    expect_fen_error("8/8/8/8/8/8/8/4K2k w QK - 0 1", ZUG_FEN_ERR_CASTLING);
    expect_fen_error("8/8/8/8/8/8/8/4K2k w kqK - 0 1", ZUG_FEN_ERR_CASTLING);
}

static void test_reject_en_passant(void)
{
    /* Wrong rank. */
    expect_fen_error("8/8/8/8/8/8/8/4K2k w - e4 0 1", ZUG_FEN_ERR_EN_PASSANT);
    /* Invalid square names. */
    expect_fen_error("8/8/8/8/8/8/8/4K2k w - e9 0 1", ZUG_FEN_ERR_EN_PASSANT);
    expect_fen_error("8/8/8/8/8/8/8/4K2k w - i3 0 1", ZUG_FEN_ERR_EN_PASSANT);
    expect_fen_error("8/8/8/8/8/8/8/4K2k w - E3 0 1", ZUG_FEN_ERR_EN_PASSANT);
}

static void test_reject_halfmove(void)
{
    expect_fen_error("8/8/8/8/8/8/8/4K2k w - - -1 1", ZUG_FEN_ERR_HALFMOVE);
    expect_fen_error("8/8/8/8/8/8/8/4K2k w - - 1x 1", ZUG_FEN_ERR_HALFMOVE);
    expect_fen_error("8/8/8/8/8/8/8/4K2k w - - 00 1", ZUG_FEN_ERR_HALFMOVE);
    /* One beyond INT_MAX. */
    expect_fen_error("8/8/8/8/8/8/8/4K2k w - - 2147483648 1",
                     ZUG_FEN_ERR_HALFMOVE);
    /* Far beyond int. */
    expect_fen_error("8/8/8/8/8/8/8/4K2k w - - 99999999999999999999 1",
                     ZUG_FEN_ERR_HALFMOVE);
}

static void test_reject_fullmove(void)
{
    expect_fen_error("8/8/8/8/8/8/8/4K2k w - - 0 0", ZUG_FEN_ERR_FULLMOVE);
    expect_fen_error("8/8/8/8/8/8/8/4K2k w - - 0 01", ZUG_FEN_ERR_FULLMOVE);
}

static void test_reject_invariants(void)
{
    /* Missing black king. */
    expect_fen_error("8/8/8/8/8/8/8/4K3 w - - 0 1", ZUG_FEN_ERR_INVARIANTS);
    /* Two white kings. */
    expect_fen_error("4k3/8/8/8/8/8/8/4K2K w - - 0 1", ZUG_FEN_ERR_INVARIANTS);
    /* White pawn on rank 8. */
    expect_fen_error("P7/8/8/8/8/8/8/4K2k w - - 0 1", ZUG_FEN_ERR_INVARIANTS);
}

static void test_parse_legal_policy(void)
{
    ZugPosition pos;
    ZugFenError error = ZUG_FEN_OK;

    TEST_ASSERT_TRUE(zug_fen_parse_legal(STARTPOS_FEN, &pos, &error));
    TEST_ASSERT_EQUAL_INT(ZUG_FEN_OK, error);
    TEST_ASSERT_TRUE(zug_position_is_legal(&pos));

    TEST_ASSERT_TRUE(
        zug_fen_parse("r3k2r/8/8/8/8/8/8/4K3 w KQkq - 0 1", &pos, &error));
    TEST_ASSERT_FALSE(zug_fen_parse_legal("r3k2r/8/8/8/8/8/8/4K3 w KQkq - 0 1",
                                          &pos, &error));
    TEST_ASSERT_EQUAL_INT(ZUG_FEN_ERR_LEGALITY, error);

    TEST_ASSERT_FALSE(
        zug_fen_parse_legal("4k3/8/8/8/8/8/4r3/4K3 b - - 0 1", &pos, &error));
    TEST_ASSERT_EQUAL_INT(ZUG_FEN_ERR_LEGALITY, error);

    TEST_ASSERT_FALSE(
        zug_fen_parse_legal("8/8/8/8/8/8/4k3/4K3 w - - 0 1", &pos, &error));
    TEST_ASSERT_EQUAL_INT(ZUG_FEN_ERR_LEGALITY, error);
}

static void test_parse_success_implies_valid(void)
{
    ZugPosition pos;

    expect_parse_ok(STARTPOS_FEN, &pos);
    TEST_ASSERT_TRUE(zug_position_is_valid(&pos));

    expect_parse_ok(KIWI_FEN, &pos);
    TEST_ASSERT_TRUE(zug_position_is_valid(&pos));
}

static void test_parse_with_null_error(void)
{
    ZugPosition pos;

    TEST_ASSERT_TRUE(zug_fen_parse(STARTPOS_FEN, &pos, NULL));
    TEST_ASSERT_TRUE(zug_position_is_valid(&pos));
}

static void test_error_strings(void)
{
    static const ZugFenError codes[] = {
        ZUG_FEN_OK,
        ZUG_FEN_ERR_NULL_OR_EMPTY,
        ZUG_FEN_ERR_FIELD_COUNT,
        ZUG_FEN_ERR_PLACEMENT,
        ZUG_FEN_ERR_SIDE_TO_MOVE,
        ZUG_FEN_ERR_CASTLING,
        ZUG_FEN_ERR_EN_PASSANT,
        ZUG_FEN_ERR_HALFMOVE,
        ZUG_FEN_ERR_FULLMOVE,
        ZUG_FEN_ERR_INVARIANTS,
        ZUG_FEN_ERR_LEGALITY,
    };

    for (size_t i = 0; i < sizeof(codes) / sizeof(codes[0]); ++i) {
        const char *message = zug_fen_error_string(codes[i]);

        TEST_ASSERT_NOT_NULL(message);
        /* TEST_ASSERT_NOT_NULL aborts the test on NULL, so `message`
         * is non-NULL here; cppcheck does not model Unity's
         * abort-on-failure and would otherwise report a false
         * positive. */
        // cppcheck-suppress nullPointerRedundantCheck
        TEST_ASSERT_TRUE(strlen(message) > 0);
        TEST_ASSERT_NOT_EQUAL(0, strcmp(message, "?"));
    }
    TEST_ASSERT_EQUAL_STRING("?", zug_fen_error_string((ZugFenError)999));
}

static void test_format_rejects_null_and_small_buffers(void)
{
    ZugPosition pos;
    char out[ZUG_FEN_STRING_SIZE];
    int length;

    zug_position_startpos(&pos);
    TEST_ASSERT_EQUAL_INT(-1, zug_fen_format(NULL, out, sizeof(out)));
    TEST_ASSERT_EQUAL_INT(-1, zug_fen_format(&pos, NULL, sizeof(out)));
    TEST_ASSERT_EQUAL_INT(-1, zug_fen_format(&pos, out, 0));

    length = zug_fen_format(&pos, out, sizeof(out));
    TEST_ASSERT_EQUAL_INT((int)strlen(STARTPOS_FEN), length);
    /* One byte too small. */
    TEST_ASSERT_EQUAL_INT(-1, zug_fen_format(&pos, out, (size_t)length));
    /* Exact required size succeeds. */
    TEST_ASSERT_EQUAL_INT(length,
                          zug_fen_format(&pos, out, (size_t)length + 1));
    TEST_ASSERT_EQUAL_STRING(STARTPOS_FEN, out);
}

static void test_format_rejects_corrupted_mailbox(void)
{
    ZugPosition pos;
    char out[ZUG_FEN_STRING_SIZE];

    zug_position_startpos(&pos);
    /* Deliberate corruption-injection test: an out-of-range mailbox
     * value must be rejected by zug_fen_format. */
    pos.mailbox[ZUG_SQUARE_E4] =
        (ZugPiece)99; // NOLINT(clang-analyzer-optin.core.EnumCastOutOfRange)
    TEST_ASSERT_EQUAL_INT(-1, zug_fen_format(&pos, out, sizeof(out)));

    zug_position_startpos(&pos);
    pos.mailbox[ZUG_SQUARE_E4] = (ZugPiece)ZUG_PIECE_COUNT;
    TEST_ASSERT_EQUAL_INT(-1, zug_fen_format(&pos, out, sizeof(out)));
}

/* Direction two: parse(format(pos)) == pos for a consistent pos. */
static void test_format_then_parse_round_trip(void)
{
    ZugPosition pos;
    ZugPosition parsed;
    char fen[ZUG_FEN_STRING_SIZE];

    zug_position_startpos(&pos);
    pos.side_to_move = ZUG_BLACK;
    pos.castling_rights =
        (uint8_t)(ZUG_CASTLING_WHITE_KINGSIDE | ZUG_CASTLING_BLACK_QUEENSIDE);
    pos.en_passant_square = ZUG_SQUARE_E6;
    pos.halfmove_clock = 7;
    pos.fullmove_number = 24;
    TEST_ASSERT_TRUE(zug_position_is_valid(&pos));

    TEST_ASSERT_EQUAL_INT(
        (int)strlen("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR b Kq e6 7 24"),
        zug_fen_format(&pos, fen, sizeof(fen)));
    TEST_ASSERT_EQUAL_STRING(
        "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR b Kq e6 7 24", fen);

    TEST_ASSERT_TRUE(zug_fen_parse(fen, &parsed, NULL));
    assert_positions_equal(&pos, &parsed);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_parse_startpos_matches_startpos);
    RUN_TEST(test_format_startpos_golden);
    RUN_TEST(test_round_trips);
    RUN_TEST(test_kiwipete_fields);
    RUN_TEST(test_parse_counters_max_int);
    RUN_TEST(test_parse_all_empty_ranks);
    RUN_TEST(test_parse_null_input);
    RUN_TEST(test_reject_empty_and_whitespace_only);
    RUN_TEST(test_reject_field_count);
    RUN_TEST(test_reject_placement);
    RUN_TEST(test_reject_side_to_move);
    RUN_TEST(test_reject_castling);
    RUN_TEST(test_reject_en_passant);
    RUN_TEST(test_reject_halfmove);
    RUN_TEST(test_reject_fullmove);
    RUN_TEST(test_reject_invariants);
    RUN_TEST(test_parse_legal_policy);
    RUN_TEST(test_parse_success_implies_valid);
    RUN_TEST(test_parse_with_null_error);
    RUN_TEST(test_error_strings);
    RUN_TEST(test_format_rejects_null_and_small_buffers);
    RUN_TEST(test_format_rejects_corrupted_mailbox);
    RUN_TEST(test_format_then_parse_round_trip);
    return UNITY_END();
}
