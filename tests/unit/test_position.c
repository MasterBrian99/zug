#include <string.h>

#include "unity.h"
#include "zug/bitboard.h"
#include "zug/fen.h"
#include "zug/legal.h"
#include "zug/position.h"
#include "zug/types.h"

void setUp(void) {}

void tearDown(void) {}

/* Consistently remove whatever piece occupies a square. */
static void remove_piece_at(ZugPosition *pos, ZugSquare square)
{
    ZugPiece piece = pos->mailbox[square];
    ZugBitboard bit = zug_bb_square(square);

    TEST_ASSERT_NOT_EQUAL(ZUG_PIECE_NONE, piece);
    pos->mailbox[square] = ZUG_PIECE_NONE;
    pos->pieces[zug_piece_type(piece)] &= ~bit;
    pos->colors[zug_piece_color(piece)] &= ~bit;
    pos->occupancy &= ~bit;
}

/* Consistently place a piece on an empty square. */
static void add_piece_at(ZugPosition *pos, ZugSquare square, ZugPiece piece)
{
    ZugBitboard bit = zug_bb_square(square);

    TEST_ASSERT_EQUAL_INT(ZUG_PIECE_NONE, pos->mailbox[square]);
    pos->mailbox[square] = piece;
    pos->pieces[zug_piece_type(piece)] |= bit;
    pos->colors[zug_piece_color(piece)] |= bit;
    pos->occupancy |= bit;
}

static void test_startpos_mailbox(void)
{
    static const ZugPieceType back_rank[ZUG_FILE_COUNT] = {
        ZUG_ROOK, ZUG_KNIGHT, ZUG_BISHOP, ZUG_QUEEN,
        ZUG_KING, ZUG_BISHOP, ZUG_KNIGHT, ZUG_ROOK,
    };
    ZugPosition pos;

    zug_position_startpos(&pos);

    for (int file = 0; file < ZUG_FILE_COUNT; ++file) {
        ZugSquare white_back = zug_square_make((ZugFile)file, ZUG_RANK_1);
        ZugSquare white_pawn = zug_square_make((ZugFile)file, ZUG_RANK_2);
        ZugSquare black_pawn = zug_square_make((ZugFile)file, ZUG_RANK_7);
        ZugSquare black_back = zug_square_make((ZugFile)file, ZUG_RANK_8);

        TEST_ASSERT_EQUAL_INT(zug_piece_make(ZUG_WHITE, back_rank[file]),
                              pos.mailbox[white_back]);
        TEST_ASSERT_EQUAL_INT(ZUG_WHITE_PAWN, pos.mailbox[white_pawn]);
        TEST_ASSERT_EQUAL_INT(ZUG_BLACK_PAWN, pos.mailbox[black_pawn]);
        TEST_ASSERT_EQUAL_INT(zug_piece_make(ZUG_BLACK, back_rank[file]),
                              pos.mailbox[black_back]);
    }
    for (int rank = ZUG_RANK_3; rank <= ZUG_RANK_6; ++rank) {
        for (int file = 0; file < ZUG_FILE_COUNT; ++file) {
            ZugSquare square = zug_square_make((ZugFile)file, (ZugRank)rank);

            TEST_ASSERT_EQUAL_INT(ZUG_PIECE_NONE, pos.mailbox[square]);
        }
    }
}

static void test_startpos_fields(void)
{
    ZugPosition pos;

    zug_position_startpos(&pos);

    TEST_ASSERT_EQUAL_INT(ZUG_WHITE, pos.side_to_move);
    TEST_ASSERT_EQUAL_UINT8(ZUG_CASTLING_ALL, pos.castling_rights);
    TEST_ASSERT_EQUAL_INT(ZUG_SQUARE_NONE, pos.en_passant_square);
    TEST_ASSERT_EQUAL_INT(0, pos.halfmove_clock);
    TEST_ASSERT_EQUAL_INT(1, pos.fullmove_number);
}

static void test_startpos_bitboards(void)
{
    ZugPosition pos;

    zug_position_startpos(&pos);

    TEST_ASSERT_EQUAL_HEX64(0x000000000000FFFFULL, pos.colors[ZUG_WHITE]);
    TEST_ASSERT_EQUAL_HEX64(0xFFFF000000000000ULL, pos.colors[ZUG_BLACK]);
    TEST_ASSERT_EQUAL_HEX64(0xFFFF00000000FFFFULL, pos.occupancy);
    TEST_ASSERT_EQUAL_HEX64(0x00FF00000000FF00ULL, pos.pieces[ZUG_PAWN]);
    TEST_ASSERT_EQUAL_HEX64(0x4200000000000042ULL, pos.pieces[ZUG_KNIGHT]);
    TEST_ASSERT_EQUAL_HEX64(0x2400000000000024ULL, pos.pieces[ZUG_BISHOP]);
    TEST_ASSERT_EQUAL_HEX64(0x8100000000000081ULL, pos.pieces[ZUG_ROOK]);
    TEST_ASSERT_EQUAL_HEX64(0x0800000000000008ULL, pos.pieces[ZUG_QUEEN]);
    TEST_ASSERT_EQUAL_HEX64(0x1000000000000010ULL, pos.pieces[ZUG_KING]);
    TEST_ASSERT_EQUAL_INT(16, zug_bb_popcount(pos.colors[ZUG_WHITE]));
    TEST_ASSERT_EQUAL_INT(16, zug_bb_popcount(pos.colors[ZUG_BLACK]));
    TEST_ASSERT_EQUAL_INT(32, zug_bb_popcount(pos.occupancy));
}

static void test_startpos_is_valid(void)
{
    ZugPosition pos;

    zug_position_startpos(&pos);
    TEST_ASSERT_TRUE(zug_position_is_valid(&pos));
}

static void test_null_position_is_invalid(void)
{
    TEST_ASSERT_FALSE(zug_position_is_valid(NULL));
}

static void test_missing_king_is_invalid(void)
{
    ZugPosition pos;

    zug_position_startpos(&pos);
    remove_piece_at(&pos, ZUG_SQUARE_E1);
    TEST_ASSERT_FALSE(zug_position_is_valid(&pos));
}

static void test_two_extra_kings_is_invalid(void)
{
    ZugPosition pos;

    zug_position_startpos(&pos);
    add_piece_at(&pos, ZUG_SQUARE_E4, ZUG_WHITE_KING);
    TEST_ASSERT_FALSE(zug_position_is_valid(&pos));
}

static void test_pawn_on_rank_eight_is_invalid(void)
{
    ZugPosition pos;

    zug_position_startpos(&pos);
    remove_piece_at(&pos, ZUG_SQUARE_A8);
    remove_piece_at(&pos, ZUG_SQUARE_A2);
    add_piece_at(&pos, ZUG_SQUARE_A8, ZUG_WHITE_PAWN);
    TEST_ASSERT_FALSE(zug_position_is_valid(&pos));
}

static void test_pawn_on_rank_one_is_invalid(void)
{
    ZugPosition pos;

    zug_position_startpos(&pos);
    remove_piece_at(&pos, ZUG_SQUARE_D1);
    remove_piece_at(&pos, ZUG_SQUARE_D2);
    add_piece_at(&pos, ZUG_SQUARE_D1, ZUG_BLACK_PAWN);
    TEST_ASSERT_FALSE(zug_position_is_valid(&pos));
}

static void test_mailbox_ahead_of_bitboards_is_invalid(void)
{
    ZugPosition pos;

    zug_position_startpos(&pos);
    pos.mailbox[ZUG_SQUARE_E4] = ZUG_WHITE_PAWN;
    TEST_ASSERT_FALSE(zug_position_is_valid(&pos));
}

static void test_bitboards_ahead_of_mailbox_is_invalid(void)
{
    ZugPosition pos;
    ZugBitboard bit = zug_bb_square(ZUG_SQUARE_E4);

    zug_position_startpos(&pos);
    pos.pieces[ZUG_PAWN] |= bit;
    pos.colors[ZUG_WHITE] |= bit;
    TEST_ASSERT_FALSE(zug_position_is_valid(&pos));
}

static void test_overlapping_colors_are_invalid(void)
{
    ZugPosition pos;

    zug_position_startpos(&pos);
    add_piece_at(&pos, ZUG_SQUARE_E4, ZUG_WHITE_PAWN);
    pos.colors[ZUG_BLACK] |= zug_bb_square(ZUG_SQUARE_E4);
    TEST_ASSERT_FALSE(zug_position_is_valid(&pos));
}

static void test_wrong_occupancy_is_invalid(void)
{
    ZugPosition pos;

    zug_position_startpos(&pos);
    pos.occupancy |= zug_bb_square(ZUG_SQUARE_E4);
    TEST_ASSERT_FALSE(zug_position_is_valid(&pos));
}

static void test_invalid_side_to_move_is_invalid(void)
{
    ZugPosition pos;

    zug_position_startpos(&pos);
    pos.side_to_move = ZUG_COLOR_NONE;
    TEST_ASSERT_FALSE(zug_position_is_valid(&pos));
}

static void test_negative_halfmove_clock_is_invalid(void)
{
    ZugPosition pos;

    zug_position_startpos(&pos);
    pos.halfmove_clock = -1;
    TEST_ASSERT_FALSE(zug_position_is_valid(&pos));
}

static void test_fullmove_number_below_one_is_invalid(void)
{
    ZugPosition pos;

    zug_position_startpos(&pos);
    pos.fullmove_number = 0;
    TEST_ASSERT_FALSE(zug_position_is_valid(&pos));
}

static void test_castling_bits_outside_mask_are_invalid(void)
{
    ZugPosition pos;

    zug_position_startpos(&pos);
    pos.castling_rights = 0x1F;
    TEST_ASSERT_FALSE(zug_position_is_valid(&pos));
}

static void test_en_passant_rank_rules(void)
{
    ZugPosition pos;

    zug_position_startpos(&pos);

    pos.en_passant_square = ZUG_SQUARE_E3;
    TEST_ASSERT_TRUE(zug_position_is_valid(&pos));

    pos.en_passant_square = ZUG_SQUARE_E6;
    TEST_ASSERT_TRUE(zug_position_is_valid(&pos));

    pos.en_passant_square = ZUG_SQUARE_E4;
    TEST_ASSERT_FALSE(zug_position_is_valid(&pos));

    pos.en_passant_square = ZUG_SQUARE_A1;
    TEST_ASSERT_FALSE(zug_position_is_valid(&pos));

    /* Deliberate corruption-injection test: an out-of-range en
     * passant square must fail validation. */
    pos.en_passant_square =
        (ZugSquare)99; // NOLINT(clang-analyzer-optin.core.EnumCastOutOfRange)
    TEST_ASSERT_FALSE(zug_position_is_valid(&pos));
}

static void test_full_legality_accepts_startpos(void)
{
    ZugPosition pos;

    zug_position_startpos(&pos);
    TEST_ASSERT_TRUE(zug_position_is_legal(&pos));
}

static void test_full_legality_rejects_structural_only_cases(void)
{
    ZugPosition pos;

    zug_position_startpos(&pos);
    pos.castling_rights = ZUG_CASTLING_WHITE_KINGSIDE;
    pos.mailbox[ZUG_SQUARE_H1] = ZUG_PIECE_NONE;
    pos.pieces[ZUG_ROOK] &= ~zug_bb_square(ZUG_SQUARE_H1);
    pos.colors[ZUG_WHITE] &= ~zug_bb_square(ZUG_SQUARE_H1);
    pos.occupancy &= ~zug_bb_square(ZUG_SQUARE_H1);
    TEST_ASSERT_TRUE(zug_position_is_valid(&pos));
    TEST_ASSERT_FALSE(zug_position_is_legal(&pos));
}

static void test_full_legality_allows_side_to_move_in_check(void)
{
    ZugPosition pos;

    TEST_ASSERT_TRUE(
        zug_fen_parse("4k3/8/8/8/8/8/4r3/4K3 w - - 0 1", &pos, NULL));
    TEST_ASSERT_TRUE(zug_position_is_legal(&pos));
}

static void test_full_legality_rejects_impossible_check_states(void)
{
    ZugPosition pos;

    TEST_ASSERT_TRUE(
        zug_fen_parse("4k3/8/8/8/8/8/8/4RK2 w - - 0 1", &pos, NULL));
    TEST_ASSERT_FALSE(zug_position_is_legal(&pos));
    TEST_ASSERT_TRUE(
        zug_fen_parse("4k3/8/8/8/8/8/5r2/4RK2 w - - 0 1", &pos, NULL));
    TEST_ASSERT_FALSE(zug_position_is_legal(&pos));
}

static void test_full_legality_rejects_adjacent_kings(void)
{
    ZugPosition pos;

    TEST_ASSERT_TRUE(
        zug_fen_parse("8/8/8/8/8/8/4k3/4K3 w - - 0 1", &pos, NULL));
    TEST_ASSERT_FALSE(zug_position_is_legal(&pos));
}

static void test_partial_castling_rights_remain_valid(void)
{
    ZugPosition pos;

    zug_position_startpos(&pos);
    pos.castling_rights = ZUG_CASTLING_WHITE_KINGSIDE;
    TEST_ASSERT_TRUE(zug_position_is_valid(&pos));

    pos.castling_rights = 0;
    TEST_ASSERT_TRUE(zug_position_is_valid(&pos));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_startpos_mailbox);
    RUN_TEST(test_startpos_fields);
    RUN_TEST(test_startpos_bitboards);
    RUN_TEST(test_startpos_is_valid);
    RUN_TEST(test_null_position_is_invalid);
    RUN_TEST(test_missing_king_is_invalid);
    RUN_TEST(test_two_extra_kings_is_invalid);
    RUN_TEST(test_pawn_on_rank_eight_is_invalid);
    RUN_TEST(test_pawn_on_rank_one_is_invalid);
    RUN_TEST(test_mailbox_ahead_of_bitboards_is_invalid);
    RUN_TEST(test_bitboards_ahead_of_mailbox_is_invalid);
    RUN_TEST(test_overlapping_colors_are_invalid);
    RUN_TEST(test_wrong_occupancy_is_invalid);
    RUN_TEST(test_invalid_side_to_move_is_invalid);
    RUN_TEST(test_negative_halfmove_clock_is_invalid);
    RUN_TEST(test_fullmove_number_below_one_is_invalid);
    RUN_TEST(test_castling_bits_outside_mask_are_invalid);
    RUN_TEST(test_en_passant_rank_rules);
    RUN_TEST(test_partial_castling_rights_remain_valid);
    RUN_TEST(test_full_legality_accepts_startpos);
    RUN_TEST(test_full_legality_rejects_structural_only_cases);
    RUN_TEST(test_full_legality_allows_side_to_move_in_check);
    RUN_TEST(test_full_legality_rejects_impossible_check_states);
    RUN_TEST(test_full_legality_rejects_adjacent_kings);
    return UNITY_END();
}
