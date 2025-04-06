#include <stdbool.h>
#include <stddef.h>

#include "unity.h"
#include "zug/attacks.h"
#include "zug/bitboard.h"
#include "zug/fen.h"
#include "zug/position.h"
#include "zug/types.h"

#define COUNT_OF(array) (sizeof(array) / sizeof((array)[0]))

static const char *const KIWI_FEN =
    "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1";

void setUp(void) {}

void tearDown(void) {}

static ZugBitboard bb_from_squares(const ZugSquare *squares, size_t count)
{
    ZugBitboard bb = 0;

    for (size_t i = 0; i < count; ++i) {
        bb = zug_bb_set(bb, squares[i]);
    }
    return bb;
}

static int int_abs(int value)
{
    return value < 0 ? -value : value;
}

static void test_knight_golden_positions(void)
{
    const ZugSquare a1_expected[] = {ZUG_SQUARE_B3, ZUG_SQUARE_C2};
    const ZugSquare h8_expected[] = {ZUG_SQUARE_F7, ZUG_SQUARE_G6};
    const ZugSquare e4_expected[] = {
        ZUG_SQUARE_C3, ZUG_SQUARE_D2, ZUG_SQUARE_F2, ZUG_SQUARE_G3,
        ZUG_SQUARE_G5, ZUG_SQUARE_F6, ZUG_SQUARE_D6, ZUG_SQUARE_C5,
    };

    TEST_ASSERT_EQUAL_HEX64(bb_from_squares(a1_expected, COUNT_OF(a1_expected)),
                            zug_attacks_knight(ZUG_SQUARE_A1));
    TEST_ASSERT_EQUAL_HEX64(bb_from_squares(h8_expected, COUNT_OF(h8_expected)),
                            zug_attacks_knight(ZUG_SQUARE_H8));
    TEST_ASSERT_EQUAL_HEX64(bb_from_squares(e4_expected, COUNT_OF(e4_expected)),
                            zug_attacks_knight(ZUG_SQUARE_E4));
}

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

static void test_king_golden_positions(void)
{
    const ZugSquare a1_expected[] = {ZUG_SQUARE_A2, ZUG_SQUARE_B1,
                                     ZUG_SQUARE_B2};
    const ZugSquare h8_expected[] = {ZUG_SQUARE_G8, ZUG_SQUARE_G7,
                                     ZUG_SQUARE_H7};
    const ZugSquare e4_expected[] = {
        ZUG_SQUARE_D3, ZUG_SQUARE_E3, ZUG_SQUARE_F3, ZUG_SQUARE_D4,
        ZUG_SQUARE_F4, ZUG_SQUARE_D5, ZUG_SQUARE_E5, ZUG_SQUARE_F5,
    };

    TEST_ASSERT_EQUAL_HEX64(bb_from_squares(a1_expected, COUNT_OF(a1_expected)),
                            zug_attacks_king(ZUG_SQUARE_A1));
    TEST_ASSERT_EQUAL_HEX64(bb_from_squares(h8_expected, COUNT_OF(h8_expected)),
                            zug_attacks_king(ZUG_SQUARE_H8));
    TEST_ASSERT_EQUAL_HEX64(bb_from_squares(e4_expected, COUNT_OF(e4_expected)),
                            zug_attacks_king(ZUG_SQUARE_E4));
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

static void test_pawn_golden_positions(void)
{
    const ZugSquare white_a2[] = {ZUG_SQUARE_B3};
    const ZugSquare white_h2[] = {ZUG_SQUARE_G3};
    const ZugSquare white_e4[] = {ZUG_SQUARE_D5, ZUG_SQUARE_F5};
    const ZugSquare black_e4[] = {ZUG_SQUARE_D3, ZUG_SQUARE_F3};
    const ZugSquare black_a7[] = {ZUG_SQUARE_B6};

    TEST_ASSERT_EQUAL_HEX64(bb_from_squares(white_a2, COUNT_OF(white_a2)),
                            zug_attacks_pawn(ZUG_WHITE, ZUG_SQUARE_A2));
    TEST_ASSERT_EQUAL_HEX64(bb_from_squares(white_h2, COUNT_OF(white_h2)),
                            zug_attacks_pawn(ZUG_WHITE, ZUG_SQUARE_H2));
    TEST_ASSERT_EQUAL_HEX64(bb_from_squares(white_e4, COUNT_OF(white_e4)),
                            zug_attacks_pawn(ZUG_WHITE, ZUG_SQUARE_E4));
    TEST_ASSERT_EQUAL_HEX64(bb_from_squares(black_e4, COUNT_OF(black_e4)),
                            zug_attacks_pawn(ZUG_BLACK, ZUG_SQUARE_E4));
    TEST_ASSERT_EQUAL_HEX64(bb_from_squares(black_a7, COUNT_OF(black_a7)),
                            zug_attacks_pawn(ZUG_BLACK, ZUG_SQUARE_A7));
    TEST_ASSERT_EQUAL_HEX64(0, zug_attacks_pawn(ZUG_WHITE, ZUG_SQUARE_A8));
    TEST_ASSERT_EQUAL_HEX64(0, zug_attacks_pawn(ZUG_BLACK, ZUG_SQUARE_H1));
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

static void test_queen_equals_bishop_or_rook(void)
{
    ZugPosition startpos;
    ZugBitboard occupancies[3];

    zug_position_startpos(&startpos);
    occupancies[0] = 0;
    occupancies[1] = startpos.occupancy;
    occupancies[2] = ~(ZugBitboard)0;

    for (size_t i = 0; i < COUNT_OF(occupancies); ++i) {
        for (int square = 0; square < ZUG_SQUARE_COUNT; ++square) {
            ZugBitboard expected =
                zug_attacks_bishop((ZugSquare)square, occupancies[i]) |
                zug_attacks_rook((ZugSquare)square, occupancies[i]);

            TEST_ASSERT_EQUAL_HEX64_MESSAGE(
                expected, zug_attacks_queen((ZugSquare)square, occupancies[i]),
                zug_square_name((ZugSquare)square));
        }
    }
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

static void test_startpos_piece_attacks(void)
{
    ZugPosition pos;
    const ZugSquare knight_b1[] = {ZUG_SQUARE_A3, ZUG_SQUARE_C3, ZUG_SQUARE_D2};
    const ZugSquare rook_a1[] = {ZUG_SQUARE_A2, ZUG_SQUARE_B1};
    const ZugSquare bishop_c1[] = {ZUG_SQUARE_B2, ZUG_SQUARE_D2};
    const ZugSquare queen_d1[] = {ZUG_SQUARE_C1, ZUG_SQUARE_E1, ZUG_SQUARE_C2,
                                  ZUG_SQUARE_D2, ZUG_SQUARE_E2};
    const ZugSquare king_e1[] = {ZUG_SQUARE_D1, ZUG_SQUARE_F1, ZUG_SQUARE_D2,
                                 ZUG_SQUARE_E2, ZUG_SQUARE_F2};
    const ZugSquare pawn_e2[] = {ZUG_SQUARE_D3, ZUG_SQUARE_F3};
    const ZugSquare pawn_e7[] = {ZUG_SQUARE_D6, ZUG_SQUARE_F6};
    const ZugSquare knight_g8[] = {ZUG_SQUARE_E7, ZUG_SQUARE_F6, ZUG_SQUARE_H6};

    zug_position_startpos(&pos);

    TEST_ASSERT_EQUAL_INT(ZUG_WHITE_KNIGHT, pos.mailbox[ZUG_SQUARE_B1]);
    TEST_ASSERT_EQUAL_HEX64(bb_from_squares(knight_b1, COUNT_OF(knight_b1)),
                            zug_attacks_piece(pos.mailbox[ZUG_SQUARE_B1],
                                              ZUG_SQUARE_B1, pos.occupancy));

    TEST_ASSERT_EQUAL_INT(ZUG_WHITE_ROOK, pos.mailbox[ZUG_SQUARE_A1]);
    TEST_ASSERT_EQUAL_HEX64(bb_from_squares(rook_a1, COUNT_OF(rook_a1)),
                            zug_attacks_piece(pos.mailbox[ZUG_SQUARE_A1],
                                              ZUG_SQUARE_A1, pos.occupancy));

    TEST_ASSERT_EQUAL_INT(ZUG_WHITE_BISHOP, pos.mailbox[ZUG_SQUARE_C1]);
    TEST_ASSERT_EQUAL_HEX64(bb_from_squares(bishop_c1, COUNT_OF(bishop_c1)),
                            zug_attacks_piece(pos.mailbox[ZUG_SQUARE_C1],
                                              ZUG_SQUARE_C1, pos.occupancy));

    TEST_ASSERT_EQUAL_INT(ZUG_WHITE_QUEEN, pos.mailbox[ZUG_SQUARE_D1]);
    TEST_ASSERT_EQUAL_HEX64(bb_from_squares(queen_d1, COUNT_OF(queen_d1)),
                            zug_attacks_piece(pos.mailbox[ZUG_SQUARE_D1],
                                              ZUG_SQUARE_D1, pos.occupancy));

    TEST_ASSERT_EQUAL_INT(ZUG_WHITE_KING, pos.mailbox[ZUG_SQUARE_E1]);
    TEST_ASSERT_EQUAL_HEX64(bb_from_squares(king_e1, COUNT_OF(king_e1)),
                            zug_attacks_piece(pos.mailbox[ZUG_SQUARE_E1],
                                              ZUG_SQUARE_E1, pos.occupancy));

    TEST_ASSERT_EQUAL_INT(ZUG_WHITE_PAWN, pos.mailbox[ZUG_SQUARE_E2]);
    TEST_ASSERT_EQUAL_HEX64(bb_from_squares(pawn_e2, COUNT_OF(pawn_e2)),
                            zug_attacks_piece(pos.mailbox[ZUG_SQUARE_E2],
                                              ZUG_SQUARE_E2, pos.occupancy));

    TEST_ASSERT_EQUAL_INT(ZUG_BLACK_PAWN, pos.mailbox[ZUG_SQUARE_E7]);
    TEST_ASSERT_EQUAL_HEX64(bb_from_squares(pawn_e7, COUNT_OF(pawn_e7)),
                            zug_attacks_piece(pos.mailbox[ZUG_SQUARE_E7],
                                              ZUG_SQUARE_E7, pos.occupancy));

    TEST_ASSERT_EQUAL_INT(ZUG_BLACK_KNIGHT, pos.mailbox[ZUG_SQUARE_G8]);
    TEST_ASSERT_EQUAL_HEX64(bb_from_squares(knight_g8, COUNT_OF(knight_g8)),
                            zug_attacks_piece(pos.mailbox[ZUG_SQUARE_G8],
                                              ZUG_SQUARE_G8, pos.occupancy));
}

static ZugBitboard expected_individual_attacks(ZugPiece piece, ZugSquare square,
                                               ZugBitboard occupied)
{
    switch (zug_piece_type(piece)) {
    case ZUG_PAWN:
        return zug_attacks_pawn(zug_piece_color(piece), square);
    case ZUG_KNIGHT:
        return zug_attacks_knight(square);
    case ZUG_BISHOP:
        return zug_attacks_bishop(square, occupied);
    case ZUG_ROOK:
        return zug_attacks_rook(square, occupied);
    case ZUG_QUEEN:
        return zug_attacks_queen(square, occupied);
    case ZUG_KING:
        return zug_attacks_king(square);
    case ZUG_PIECE_TYPE_COUNT:
    case ZUG_PIECE_TYPE_NONE:
        break;
    }
    TEST_FAIL_MESSAGE("unexpected piece type in dispatcher test");
    return 0;
}

static void test_dispatcher_matches_individual_functions(void)
{
    ZugPosition startpos;
    ZugBitboard occupancies[3];
    const ZugSquare squares[] = {ZUG_SQUARE_A1, ZUG_SQUARE_E4, ZUG_SQUARE_H8,
                                 ZUG_SQUARE_B1};

    zug_position_startpos(&startpos);
    occupancies[0] = 0;
    occupancies[1] = startpos.occupancy;
    occupancies[2] = ~(ZugBitboard)0;

    for (size_t i = 0; i < COUNT_OF(occupancies); ++i) {
        for (size_t j = 0; j < COUNT_OF(squares); ++j) {
            for (int piece = 0; piece < ZUG_PIECE_COUNT; ++piece) {
                ZugBitboard expected = expected_individual_attacks(
                    (ZugPiece)piece, squares[j], occupancies[i]);

                TEST_ASSERT_EQUAL_HEX64_MESSAGE(
                    expected,
                    zug_attacks_piece((ZugPiece)piece, squares[j],
                                      occupancies[i]),
                    zug_square_name(squares[j]));
            }
        }
    }
}

static void test_white_and_black_pawns_differ(void)
{
    ZugBitboard white = zug_attacks_piece(ZUG_WHITE_PAWN, ZUG_SQUARE_E4, 0);
    ZugBitboard black = zug_attacks_piece(ZUG_BLACK_PAWN, ZUG_SQUARE_E4, 0);
    const ZugSquare white_expected[] = {ZUG_SQUARE_D5, ZUG_SQUARE_F5};
    const ZugSquare black_expected[] = {ZUG_SQUARE_D3, ZUG_SQUARE_F3};

    TEST_ASSERT_NOT_EQUAL_HEX64(white, black);
    TEST_ASSERT_EQUAL_HEX64(
        bb_from_squares(white_expected, COUNT_OF(white_expected)), white);
    TEST_ASSERT_EQUAL_HEX64(
        bb_from_squares(black_expected, COUNT_OF(black_expected)), black);
}

static void test_kiwipete_knight_e5_jumps_over_occupancy(void)
{
    ZugPosition pos;
    ZugFenError error = ZUG_FEN_OK;
    const ZugSquare expected_squares[] = {
        ZUG_SQUARE_C4, ZUG_SQUARE_D3, ZUG_SQUARE_F3, ZUG_SQUARE_G4,
        ZUG_SQUARE_C6, ZUG_SQUARE_G6, ZUG_SQUARE_D7, ZUG_SQUARE_F7,
    };
    ZugBitboard expected;

    TEST_ASSERT_TRUE(zug_fen_parse(KIWI_FEN, &pos, &error));
    TEST_ASSERT_EQUAL_INT(ZUG_FEN_OK, error);
    TEST_ASSERT_EQUAL_INT(ZUG_WHITE_KNIGHT, pos.mailbox[ZUG_SQUARE_E5]);
    TEST_ASSERT_TRUE(zug_bb_test(pos.occupancy, ZUG_SQUARE_F3));
    TEST_ASSERT_TRUE(zug_bb_test(pos.occupancy, ZUG_SQUARE_G6));
    TEST_ASSERT_TRUE(zug_bb_test(pos.occupancy, ZUG_SQUARE_D7));
    TEST_ASSERT_TRUE(zug_bb_test(pos.occupancy, ZUG_SQUARE_F7));

    expected = bb_from_squares(expected_squares, COUNT_OF(expected_squares));
    TEST_ASSERT_EQUAL_HEX64(expected, zug_attacks_knight(ZUG_SQUARE_E5));
    TEST_ASSERT_EQUAL_HEX64(expected,
                            zug_attacks_piece(pos.mailbox[ZUG_SQUARE_E5],
                                              ZUG_SQUARE_E5, pos.occupancy));
    TEST_ASSERT_EQUAL_INT(8, zug_bb_popcount(expected));
}

static void test_origin_square_never_in_attacks(void)
{
    ZugPosition startpos;
    ZugBitboard occupancies[3];

    zug_position_startpos(&startpos);
    occupancies[0] = 0;
    occupancies[1] = startpos.occupancy;
    occupancies[2] = ~(ZugBitboard)0;

    for (size_t i = 0; i < COUNT_OF(occupancies); ++i) {
        for (int square = 0; square < ZUG_SQUARE_COUNT; ++square) {
            for (int piece = 0; piece < ZUG_PIECE_COUNT; ++piece) {
                ZugBitboard attacks = zug_attacks_piece(
                    (ZugPiece)piece, (ZugSquare)square, occupancies[i]);

                TEST_ASSERT_FALSE_MESSAGE(
                    zug_bb_test(attacks, (ZugSquare)square),
                    zug_square_name((ZugSquare)square));
            }
        }
    }
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_knight_golden_positions);
    RUN_TEST(test_knight_properties_all_squares);
    RUN_TEST(test_king_golden_positions);
    RUN_TEST(test_king_properties_all_squares);
    RUN_TEST(test_pawn_golden_positions);
    RUN_TEST(test_pawn_properties_all_squares);
    RUN_TEST(test_rook_empty_board_e4);
    RUN_TEST(test_rook_blocker_is_inclusive);
    RUN_TEST(test_rook_edge_blocker_reaches_edge);
    RUN_TEST(test_bishop_empty_board_e4);
    RUN_TEST(test_bishop_empty_board_a1);
    RUN_TEST(test_bishop_blocker_is_inclusive);
    RUN_TEST(test_queen_equals_bishop_or_rook);
    RUN_TEST(test_queen_empty_board_e4);
    RUN_TEST(test_queen_full_board_center_attacks_neighbors_only);
    RUN_TEST(test_startpos_piece_attacks);
    RUN_TEST(test_dispatcher_matches_individual_functions);
    RUN_TEST(test_white_and_black_pawns_differ);
    RUN_TEST(test_kiwipete_knight_e5_jumps_over_occupancy);
    RUN_TEST(test_origin_square_never_in_attacks);
    return UNITY_END();
}
