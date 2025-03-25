#include <stdbool.h>
#include <stddef.h>
#include <string.h>

#include "unity.h"
#include "zug/bitboard.h"
#include "zug/fen.h"
#include "zug/move.h"
#include "zug/position.h"
#include "zug/types.h"

#define COUNT_OF(array) (sizeof(array) / sizeof((array)[0]))

static const char *const START_FEN =
    "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";

/* (FEN, UCI move) pairs covering all five move kinds and both colors:
 * quiet (g1f3, e4d5 capture, e1e2), double push (e2e4, e7e5), en
 * passant (e5d6), castling (e1g1, e8c8), promotion (a7a8q, b7a8n,
 * a2a1q), and the corner-rook capture h2h8. */
static const struct MovePair {
    const char *fen;
    const char *uci;
} SWEEP_PAIRS[] = {
    {START_FEN, "e2e4"},
    {"rnbqkbnr/pppppppp/8/8/4P3/8/PPPP1PPP/RNBQKBNR b KQkq e3 0 1", "e7e5"},
    {START_FEN, "g1f3"},
    {"rnbqkbnr/pppppppp/8/8/4P3/8/PPPP1PPP/RNBQKBNR b KQkq e3 0 1", "g8f6"},
    {"rnbqkbnr/ppp1pppp/8/3p4/4P3/8/PPPP1PPP/RNBQKBNR w KQkq - 0 2", "e4d5"},
    {"rnbqkbnr/ppp1pppp/8/3pP3/8/8/PPPP1PPP/RNBQKBNR w KQkq d6 0 3", "e5d6"},
    {"r3k2r/8/8/8/8/8/8/R3K2R w KQkq - 0 1", "e1g1"},
    {"r3k2r/8/8/8/8/8/8/R3K2R b KQkq - 0 1", "e8c8"},
    {"7k/P7/8/8/8/8/8/7K w - - 0 1", "a7a8q"},
    {"n6k/1P6/8/8/8/8/8/7K w - - 0 1", "b7a8n"},
    {"r3k2r/8/8/8/8/8/7R/R3K3 w KQkq - 0 1", "h2h8"},
    {"4k3/8/8/8/8/8/8/4K3 w - - 0 1", "e1e2"},
    {"7k/8/8/8/8/8/p7/7K b - - 0 1", "a2a1q"},
};

void setUp(void) {}

void tearDown(void) {}

static void load_fen(const char *fen, ZugPosition *pos)
{
    ZugFenError error = ZUG_FEN_OK;

    TEST_ASSERT_TRUE_MESSAGE(zug_fen_parse(fen, pos, &error), fen);
    TEST_ASSERT_EQUAL_INT(ZUG_FEN_OK, error);
}

static ZugMove parse_ok(const char *text, const ZugPosition *pos)
{
    ZugMove move = ZUG_MOVE_NONE;
    ZugMoveParseError error = ZUG_MOVE_PARSE_OK;

    TEST_ASSERT_TRUE_MESSAGE(zug_move_parse(text, pos, &move, &error), text);
    TEST_ASSERT_EQUAL_INT(ZUG_MOVE_PARSE_OK, error);
    return move;
}

static void assert_parse_move(const char *text, const ZugPosition *pos,
                              ZugSquare from, ZugSquare to, ZugMoveKind kind,
                              ZugPieceType promotion)
{
    ZugMove move = ZUG_MOVE_NONE;
    ZugMoveParseError error = ZUG_MOVE_PARSE_OK;

    TEST_ASSERT_TRUE_MESSAGE(zug_move_parse(text, pos, &move, &error), text);
    TEST_ASSERT_EQUAL_INT(ZUG_MOVE_PARSE_OK, error);
    TEST_ASSERT_EQUAL_INT(from, zug_move_from(move));
    TEST_ASSERT_EQUAL_INT(to, zug_move_to(move));
    TEST_ASSERT_EQUAL_INT(kind, zug_move_kind(move));
    TEST_ASSERT_EQUAL_INT(promotion, zug_move_promotion(move));
}

static void assert_parse_error(const char *text, const ZugPosition *pos,
                               ZugMoveParseError expected)
{
    ZugMove move = ZUG_MOVE_NONE;
    ZugMoveParseError error = ZUG_MOVE_PARSE_OK;

    TEST_ASSERT_FALSE_MESSAGE(zug_move_parse(text, pos, &move, &error), text);
    TEST_ASSERT_EQUAL_INT(expected, error);
}

static void assert_positions_equal(const ZugPosition *actual,
                                   const ZugPosition *expected)
{
    for (int type = 0; type < ZUG_PIECE_TYPE_COUNT; ++type) {
        TEST_ASSERT_EQUAL_HEX64(expected->pieces[type], actual->pieces[type]);
    }
    for (int color = 0; color < ZUG_COLOR_COUNT; ++color) {
        TEST_ASSERT_EQUAL_HEX64(expected->colors[color], actual->colors[color]);
    }
    TEST_ASSERT_EQUAL_HEX64(expected->occupancy, actual->occupancy);
    for (int square = 0; square < ZUG_SQUARE_COUNT; ++square) {
        TEST_ASSERT_EQUAL_INT_MESSAGE(expected->mailbox[square],
                                      actual->mailbox[square],
                                      zug_square_name((ZugSquare)square));
    }
    TEST_ASSERT_EQUAL_INT(expected->side_to_move, actual->side_to_move);
    TEST_ASSERT_EQUAL_HEX8(expected->castling_rights, actual->castling_rights);
    TEST_ASSERT_EQUAL_INT(expected->en_passant_square,
                          actual->en_passant_square);
    TEST_ASSERT_EQUAL_INT(expected->halfmove_clock, actual->halfmove_clock);
    TEST_ASSERT_EQUAL_INT(expected->fullmove_number, actual->fullmove_number);
}

/* Generic post-make invariants that hold for every (FEN, move) pair. */
static void assert_make_invariants(const ZugPosition *after, ZugMove move,
                                   ZugColor mover)
{
    ZugSquare from = zug_move_from(move);
    ZugSquare to = zug_move_to(move);
    ZugPiece at_to = after->mailbox[to];

    TEST_ASSERT_TRUE(zug_position_is_valid(after));
    TEST_ASSERT_EQUAL_INT(ZUG_PIECE_NONE, after->mailbox[from]);
    TEST_ASSERT_NOT_EQUAL_INT(ZUG_PIECE_NONE, at_to);
    if (zug_move_kind(move) == ZUG_MOVE_KIND_PROMOTION) {
        TEST_ASSERT_EQUAL_INT(zug_move_promotion(move), zug_piece_type(at_to));
    } else {
        TEST_ASSERT_EQUAL_INT(mover, zug_piece_color(at_to));
    }
    TEST_ASSERT_EQUAL_INT(mover == ZUG_WHITE ? ZUG_BLACK : ZUG_WHITE,
                          after->side_to_move);
}

/* ---- encoding ---- */

static void test_move_encoding_round_trip(void)
{
    static const ZugSquare squares[] = {ZUG_SQUARE_A1, ZUG_SQUARE_E4,
                                        ZUG_SQUARE_H8};
    static const ZugMoveKind kinds[] = {
        ZUG_MOVE_KIND_QUIET,
        ZUG_MOVE_KIND_DOUBLE_PUSH,
        ZUG_MOVE_KIND_EN_PASSANT,
        ZUG_MOVE_KIND_CASTLING,
    };
    static const ZugPieceType promotions[] = {ZUG_KNIGHT, ZUG_BISHOP, ZUG_ROOK,
                                              ZUG_QUEEN};

    for (size_t i = 0; i < COUNT_OF(squares); ++i) {
        for (size_t j = 0; j < COUNT_OF(squares); ++j) {
            for (size_t k = 0; k < COUNT_OF(kinds); ++k) {
                ZugMove move;

                if (squares[i] == squares[j]) {
                    continue;
                }
                move = zug_move_make(squares[i], squares[j], kinds[k],
                                     ZUG_PIECE_TYPE_NONE);
                TEST_ASSERT_EQUAL_INT(squares[i], zug_move_from(move));
                TEST_ASSERT_EQUAL_INT(squares[j], zug_move_to(move));
                TEST_ASSERT_EQUAL_INT(kinds[k], zug_move_kind(move));
                TEST_ASSERT_EQUAL_INT(ZUG_PIECE_TYPE_NONE,
                                      zug_move_promotion(move));
                TEST_ASSERT_FALSE(zug_move_is_none(move));
            }
        }
    }

    for (size_t i = 0; i < COUNT_OF(promotions); ++i) {
        ZugMove move = zug_move_make(ZUG_SQUARE_A7, ZUG_SQUARE_A8,
                                     ZUG_MOVE_KIND_PROMOTION, promotions[i]);

        TEST_ASSERT_EQUAL_INT(ZUG_MOVE_KIND_PROMOTION, zug_move_kind(move));
        TEST_ASSERT_EQUAL_INT(promotions[i], zug_move_promotion(move));
        TEST_ASSERT_EQUAL_INT(ZUG_SQUARE_A7, zug_move_from(move));
        TEST_ASSERT_EQUAL_INT(ZUG_SQUARE_A8, zug_move_to(move));
    }
}

static void test_move_none_sentinel(void)
{
    ZugMove quiet = zug_move_make(ZUG_SQUARE_A1, ZUG_SQUARE_A2,
                                  ZUG_MOVE_KIND_QUIET, ZUG_PIECE_TYPE_NONE);

    TEST_ASSERT_EQUAL_UINT32(0u, ZUG_MOVE_NONE);
    TEST_ASSERT_TRUE(zug_move_is_none(ZUG_MOVE_NONE));
    TEST_ASSERT_FALSE(zug_move_is_none(quiet));
}

static void test_move_name_golden(void)
{
    static const struct {
        ZugSquare from;
        ZugSquare to;
        ZugMoveKind kind;
        ZugPieceType promotion;
        const char *expected;
    } cases[] = {
        {ZUG_SQUARE_E2, ZUG_SQUARE_E4, ZUG_MOVE_KIND_DOUBLE_PUSH,
         ZUG_PIECE_TYPE_NONE, "e2e4"},
        {ZUG_SQUARE_E7, ZUG_SQUARE_E8, ZUG_MOVE_KIND_PROMOTION, ZUG_QUEEN,
         "e7e8q"},
        {ZUG_SQUARE_B7, ZUG_SQUARE_A8, ZUG_MOVE_KIND_PROMOTION, ZUG_KNIGHT,
         "b7a8n"},
        {ZUG_SQUARE_E1, ZUG_SQUARE_G1, ZUG_MOVE_KIND_CASTLING,
         ZUG_PIECE_TYPE_NONE, "e1g1"},
    };

    for (size_t i = 0; i < COUNT_OF(cases); ++i) {
        char buf[ZUG_MOVE_NAME_SIZE];
        ZugMove move = zug_move_make(cases[i].from, cases[i].to, cases[i].kind,
                                     cases[i].promotion);

        TEST_ASSERT_EQUAL_INT((int)strlen(cases[i].expected),
                              zug_move_name(move, buf, sizeof(buf)));
        TEST_ASSERT_EQUAL_STRING(cases[i].expected, buf);
    }
}

static void test_move_name_errors(void)
{
    ZugMove quiet = zug_move_make(ZUG_SQUARE_E2, ZUG_SQUARE_E3,
                                  ZUG_MOVE_KIND_QUIET, ZUG_PIECE_TYPE_NONE);
    ZugMove promotion = zug_move_make(ZUG_SQUARE_E7, ZUG_SQUARE_E8,
                                      ZUG_MOVE_KIND_PROMOTION, ZUG_QUEEN);
    char buf[ZUG_MOVE_NAME_SIZE];
    TEST_ASSERT_EQUAL_INT(-1, zug_move_name(quiet, NULL, sizeof(buf)));
    TEST_ASSERT_EQUAL_INT(-1, zug_move_name(quiet, buf, 0));
    TEST_ASSERT_EQUAL_INT(-1, zug_move_name(quiet, buf, 1));
    TEST_ASSERT_EQUAL_INT(-1, zug_move_name(promotion, buf, 5));
    /* invalid kind bits (5 and 6) */
    TEST_ASSERT_EQUAL_INT(
        -1, zug_move_name((ZugMove)((1u << 6) | (5u << 12)), buf, sizeof(buf)));
    TEST_ASSERT_EQUAL_INT(
        -1, zug_move_name((ZugMove)((1u << 6) | (6u << 12)), buf, sizeof(buf)));
}

static void test_move_is_capture(void)
{
    ZugPosition pos;
    ZugMove move;

    zug_position_startpos(&pos);
    move = parse_ok("e2e4", &pos);
    TEST_ASSERT_FALSE(zug_move_is_capture(&pos, move));

    load_fen("rnbqkbnr/ppp1pppp/8/3p4/4P3/8/PPPP1PPP/RNBQKBNR w KQkq - 0 2",
             &pos);
    move = parse_ok("e4d5", &pos);
    TEST_ASSERT_TRUE(zug_move_is_capture(&pos, move));

    load_fen("rnbqkbnr/ppp1pppp/8/3pP3/8/8/PPPP1PPP/RNBQKBNR w KQkq d6 0 3",
             &pos);
    move = parse_ok("e5d6", &pos);
    TEST_ASSERT_TRUE(zug_move_is_capture(&pos, move));

    load_fen("r3k2r/8/8/8/8/8/8/R3K2R w KQkq - 0 1", &pos);
    move = parse_ok("e1g1", &pos);
    TEST_ASSERT_FALSE(zug_move_is_capture(&pos, move));
}

/* ---- parsing ---- */

static void test_parse_startpos_moves(void)
{
    ZugPosition pos;

    zug_position_startpos(&pos);
    assert_parse_move("e2e4", &pos, ZUG_SQUARE_E2, ZUG_SQUARE_E4,
                      ZUG_MOVE_KIND_DOUBLE_PUSH, ZUG_PIECE_TYPE_NONE);
    assert_parse_move("e2e3", &pos, ZUG_SQUARE_E2, ZUG_SQUARE_E3,
                      ZUG_MOVE_KIND_QUIET, ZUG_PIECE_TYPE_NONE);
    assert_parse_move("g1f3", &pos, ZUG_SQUARE_G1, ZUG_SQUARE_F3,
                      ZUG_MOVE_KIND_QUIET, ZUG_PIECE_TYPE_NONE);
    assert_parse_move("b1c3", &pos, ZUG_SQUARE_B1, ZUG_SQUARE_C3,
                      ZUG_MOVE_KIND_QUIET, ZUG_PIECE_TYPE_NONE);
}

static void test_parse_syntax_errors(void)
{
    static const char *const bad[] = {NULL,   "",     "e2",   "e2e",   "e2e45",
                                      "E2E4", "e9e4", "e2e2", "e2e4e6"};
    ZugPosition pos;

    zug_position_startpos(&pos);
    for (size_t i = 0; i < COUNT_OF(bad); ++i) {
        assert_parse_error(bad[i], &pos, ZUG_MOVE_PARSE_ERR_SYNTAX);
    }
}

static void test_parse_illegal_moves(void)
{
    static const struct {
        const char *fen;
        const char *uci;
    } illegal[] = {
        {START_FEN, "e7e5"},  /* not the mover's piece */
        {START_FEN, "e2e5"},  /* pawn geometry */
        {START_FEN, "c1d2"},  /* own piece on the destination */
        {START_FEN, "f1c4"},  /* bishop path blocked by e2 pawn */
        {START_FEN, "b1b3"},  /* knight geometry */
        {START_FEN, "e2e4q"}, /* promotion letter where none */
        {START_FEN, "g1f3q"}, /* promotion letter where none */
        {"7k/P7/8/8/8/8/8/7K w - - 0 1", "a7a8"},          /* missing letter */
        {"r3k2r/8/8/8/8/8/8/R3K2R w - - 0 1", "e1g1"},     /* no right */
        {"r3k2r/8/8/8/8/8/8/R2QK2R w KQkq - 0 1", "e1c1"}, /* path blocked */
        {"4k3/8/8/8/8/8/8/4K2R w KQkq - 0 1", "e1c1"},     /* no a1 rook */
        {"4k3/8/8/8/8/4p3/4P3/4K3 w - - 0 1", "e2e4"}, /* blocked double push */
        {"4k3/8/8/8/8/4p3/4P3/4K3 w - - 0 1", "e2e3"}, /* blocked push */
    };
    ZugPosition pos;

    for (size_t i = 0; i < COUNT_OF(illegal); ++i) {
        load_fen(illegal[i].fen, &pos);
        assert_parse_error(illegal[i].uci, &pos, ZUG_MOVE_PARSE_ERR_ILLEGAL);
    }
}

static void test_parse_specials(void)
{
    static const struct {
        const char *fen;
        const char *uci;
        ZugSquare from;
        ZugSquare to;
        ZugMoveKind kind;
        ZugPieceType promotion;
    } specials[] = {
        {"rnbqkbnr/ppp1pppp/8/3pP3/8/8/PPPP1PPP/RNBQKBNR w KQkq d6 0 3", "e5d6",
         ZUG_SQUARE_E5, ZUG_SQUARE_D6, ZUG_MOVE_KIND_EN_PASSANT,
         ZUG_PIECE_TYPE_NONE},
        {"r3k2r/8/8/8/8/8/8/R3K2R w KQkq - 0 1", "e1g1", ZUG_SQUARE_E1,
         ZUG_SQUARE_G1, ZUG_MOVE_KIND_CASTLING, ZUG_PIECE_TYPE_NONE},
        {"r3k2r/8/8/8/8/8/8/R3K2R w KQkq - 0 1", "e1c1", ZUG_SQUARE_E1,
         ZUG_SQUARE_C1, ZUG_MOVE_KIND_CASTLING, ZUG_PIECE_TYPE_NONE},
        {"r3k2r/8/8/8/8/8/8/R2QK2R w KQkq - 0 1", "e1g1", ZUG_SQUARE_E1,
         ZUG_SQUARE_G1, ZUG_MOVE_KIND_CASTLING, ZUG_PIECE_TYPE_NONE},
        {"7k/P7/8/8/8/8/8/7K w - - 0 1", "a7a8q", ZUG_SQUARE_A7, ZUG_SQUARE_A8,
         ZUG_MOVE_KIND_PROMOTION, ZUG_QUEEN},
        {"7k/P7/8/8/8/8/8/7K w - - 0 1", "a7a8n", ZUG_SQUARE_A7, ZUG_SQUARE_A8,
         ZUG_MOVE_KIND_PROMOTION, ZUG_KNIGHT},
        {"n6k/1P6/8/8/8/8/8/7K w - - 0 1", "b7a8q", ZUG_SQUARE_B7,
         ZUG_SQUARE_A8, ZUG_MOVE_KIND_PROMOTION, ZUG_QUEEN},
        {"7k/8/8/8/8/8/p7/7K b - - 0 1", "a2a1q", ZUG_SQUARE_A2, ZUG_SQUARE_A1,
         ZUG_MOVE_KIND_PROMOTION, ZUG_QUEEN},
    };
    ZugPosition pos;

    for (size_t i = 0; i < COUNT_OF(specials); ++i) {
        load_fen(specials[i].fen, &pos);
        assert_parse_move(specials[i].uci, &pos, specials[i].from,
                          specials[i].to, specials[i].kind,
                          specials[i].promotion);
    }
}

/* ---- make ---- */

static void test_make_startpos_e2e4(void)
{
    ZugPosition pos;
    ZugUndo undo;
    ZugMove move;

    zug_position_startpos(&pos);
    move = parse_ok("e2e4", &pos);
    zug_position_make(&pos, move, &undo);

    TEST_ASSERT_EQUAL_INT(ZUG_PIECE_NONE, pos.mailbox[ZUG_SQUARE_E2]);
    TEST_ASSERT_EQUAL_INT(ZUG_WHITE_PAWN, pos.mailbox[ZUG_SQUARE_E4]);
    TEST_ASSERT_TRUE(zug_bb_test(pos.pieces[ZUG_PAWN], ZUG_SQUARE_E4));
    TEST_ASSERT_FALSE(zug_bb_test(pos.pieces[ZUG_PAWN], ZUG_SQUARE_E2));
    TEST_ASSERT_TRUE(zug_bb_test(pos.colors[ZUG_WHITE], ZUG_SQUARE_E4));
    TEST_ASSERT_TRUE(zug_bb_test(pos.occupancy, ZUG_SQUARE_E4));
    TEST_ASSERT_EQUAL_INT(ZUG_SQUARE_E3, pos.en_passant_square);
    TEST_ASSERT_EQUAL_INT(ZUG_BLACK, pos.side_to_move);
    TEST_ASSERT_EQUAL_INT(0, pos.halfmove_clock);
    TEST_ASSERT_EQUAL_INT(1, pos.fullmove_number);
    TEST_ASSERT_EQUAL_HEX8(ZUG_CASTLING_ALL, pos.castling_rights);
    TEST_ASSERT_TRUE(zug_position_is_valid(&pos));
}

static void test_make_startpos_g1f3(void)
{
    ZugPosition pos;
    ZugUndo undo;
    ZugMove move;

    zug_position_startpos(&pos);
    move = parse_ok("g1f3", &pos);
    zug_position_make(&pos, move, &undo);

    TEST_ASSERT_EQUAL_INT(ZUG_WHITE_KNIGHT, pos.mailbox[ZUG_SQUARE_F3]);
    TEST_ASSERT_EQUAL_INT(ZUG_SQUARE_NONE, pos.en_passant_square);
    TEST_ASSERT_EQUAL_INT(1, pos.halfmove_clock);
    TEST_ASSERT_TRUE(zug_position_is_valid(&pos));
}

static void test_make_black_reply_fullmove(void)
{
    ZugPosition pos;
    ZugUndo undo;
    ZugMove move;

    load_fen("rnbqkbnr/pppppppp/8/8/4P3/8/PPPP1PPP/RNBQKBNR b KQkq e3 0 1",
             &pos);
    move = parse_ok("g8f6", &pos);
    zug_position_make(&pos, move, &undo);

    TEST_ASSERT_EQUAL_INT(ZUG_BLACK_KNIGHT, pos.mailbox[ZUG_SQUARE_F6]);
    TEST_ASSERT_EQUAL_INT(ZUG_SQUARE_NONE, pos.en_passant_square);
    TEST_ASSERT_EQUAL_INT(1, pos.halfmove_clock);
    TEST_ASSERT_EQUAL_INT(2, pos.fullmove_number);
    TEST_ASSERT_EQUAL_INT(ZUG_WHITE, pos.side_to_move);
    TEST_ASSERT_TRUE(zug_position_is_valid(&pos));
}

static void test_make_pawn_capture_resets_clock(void)
{
    ZugPosition pos;
    ZugUndo undo;
    ZugMove move;

    load_fen("rnbqkbnr/ppp1pppp/8/3p4/4P3/8/PPPP1PPP/RNBQKBNR w KQkq - 0 2",
             &pos);
    move = parse_ok("e4d5", &pos);
    TEST_ASSERT_TRUE(zug_move_is_capture(&pos, move));
    zug_position_make(&pos, move, &undo);

    TEST_ASSERT_EQUAL_INT(ZUG_PIECE_NONE, pos.mailbox[ZUG_SQUARE_E4]);
    TEST_ASSERT_EQUAL_INT(ZUG_WHITE_PAWN, pos.mailbox[ZUG_SQUARE_D5]);
    TEST_ASSERT_FALSE(zug_bb_test(pos.pieces[ZUG_PAWN] & pos.colors[ZUG_BLACK],
                                  ZUG_SQUARE_D5));
    TEST_ASSERT_EQUAL_INT(0, pos.halfmove_clock);
    TEST_ASSERT_EQUAL_INT(2, pos.fullmove_number);
    TEST_ASSERT_EQUAL_INT(ZUG_BLACK, pos.side_to_move);
    TEST_ASSERT_TRUE(zug_position_is_valid(&pos));
}

static void test_make_en_passant(void)
{
    ZugPosition pos;
    ZugUndo undo;
    ZugMove move;

    load_fen("rnbqkbnr/ppp1pppp/8/3pP3/8/8/PPPP1PPP/RNBQKBNR w KQkq d6 0 3",
             &pos);
    move = parse_ok("e5d6", &pos);
    TEST_ASSERT_TRUE(zug_move_is_capture(&pos, move));
    zug_position_make(&pos, move, &undo);

    TEST_ASSERT_EQUAL_INT(ZUG_WHITE_PAWN, pos.mailbox[ZUG_SQUARE_D6]);
    TEST_ASSERT_EQUAL_INT(ZUG_PIECE_NONE, pos.mailbox[ZUG_SQUARE_D5]);
    TEST_ASSERT_FALSE(zug_bb_test(pos.pieces[ZUG_PAWN] & pos.colors[ZUG_BLACK],
                                  ZUG_SQUARE_D5));
    TEST_ASSERT_EQUAL_INT(ZUG_SQUARE_NONE, pos.en_passant_square);
    TEST_ASSERT_EQUAL_INT(0, pos.halfmove_clock);
    TEST_ASSERT_EQUAL_INT(3, pos.fullmove_number);
    TEST_ASSERT_EQUAL_INT(ZUG_BLACK, pos.side_to_move);
    TEST_ASSERT_TRUE(zug_position_is_valid(&pos));
}

static void test_make_castling(void)
{
    ZugPosition pos;
    ZugUndo undo;
    ZugMove move;

    load_fen("r3k2r/8/8/8/8/8/8/R3K2R w KQkq - 0 1", &pos);
    move = parse_ok("e1g1", &pos);
    zug_position_make(&pos, move, &undo);

    TEST_ASSERT_EQUAL_INT(ZUG_WHITE_KING, pos.mailbox[ZUG_SQUARE_G1]);
    TEST_ASSERT_EQUAL_INT(ZUG_WHITE_ROOK, pos.mailbox[ZUG_SQUARE_F1]);
    TEST_ASSERT_EQUAL_INT(ZUG_PIECE_NONE, pos.mailbox[ZUG_SQUARE_E1]);
    TEST_ASSERT_EQUAL_INT(ZUG_PIECE_NONE, pos.mailbox[ZUG_SQUARE_H1]);
    TEST_ASSERT_EQUAL_HEX8(ZUG_CASTLING_BLACK_KINGSIDE |
                               ZUG_CASTLING_BLACK_QUEENSIDE,
                           pos.castling_rights);
    TEST_ASSERT_EQUAL_INT(1, pos.halfmove_clock);
    TEST_ASSERT_EQUAL_INT(1, pos.fullmove_number);
    TEST_ASSERT_TRUE(zug_position_is_valid(&pos));

    load_fen("r3k2r/8/8/8/8/8/8/R3K2R w KQkq - 0 1", &pos);
    move = parse_ok("e1c1", &pos);
    zug_position_make(&pos, move, &undo);

    TEST_ASSERT_EQUAL_INT(ZUG_WHITE_KING, pos.mailbox[ZUG_SQUARE_C1]);
    TEST_ASSERT_EQUAL_INT(ZUG_WHITE_ROOK, pos.mailbox[ZUG_SQUARE_D1]);
    TEST_ASSERT_EQUAL_HEX8(ZUG_CASTLING_BLACK_KINGSIDE |
                               ZUG_CASTLING_BLACK_QUEENSIDE,
                           pos.castling_rights);
    TEST_ASSERT_TRUE(zug_position_is_valid(&pos));

    load_fen("r3k2r/8/8/8/8/8/8/R3K2R b KQkq - 0 1", &pos);
    move = parse_ok("e8g8", &pos);
    zug_position_make(&pos, move, &undo);

    TEST_ASSERT_EQUAL_INT(ZUG_BLACK_KING, pos.mailbox[ZUG_SQUARE_G8]);
    TEST_ASSERT_EQUAL_INT(ZUG_BLACK_ROOK, pos.mailbox[ZUG_SQUARE_F8]);
    TEST_ASSERT_EQUAL_HEX8(ZUG_CASTLING_WHITE_KINGSIDE |
                               ZUG_CASTLING_WHITE_QUEENSIDE,
                           pos.castling_rights);
    TEST_ASSERT_EQUAL_INT(2, pos.fullmove_number);
    TEST_ASSERT_TRUE(zug_position_is_valid(&pos));
}

static void test_make_rook_leaves_corner(void)
{
    ZugPosition pos;
    ZugUndo undo;
    ZugMove move;

    load_fen("r3k2r/8/8/8/8/8/8/R3K2R w KQkq - 0 1", &pos);
    move = parse_ok("h1g1", &pos);
    zug_position_make(&pos, move, &undo);

    TEST_ASSERT_EQUAL_INT(ZUG_WHITE_ROOK, pos.mailbox[ZUG_SQUARE_G1]);
    TEST_ASSERT_EQUAL_INT(ZUG_PIECE_NONE, pos.mailbox[ZUG_SQUARE_H1]);
    TEST_ASSERT_EQUAL_HEX8(ZUG_CASTLING_WHITE_QUEENSIDE |
                               ZUG_CASTLING_BLACK_KINGSIDE |
                               ZUG_CASTLING_BLACK_QUEENSIDE,
                           pos.castling_rights);
    TEST_ASSERT_TRUE(zug_position_is_valid(&pos));
}

static void test_make_capture_corner_rook(void)
{
    ZugPosition pos;
    ZugUndo undo;
    ZugMove move;

    load_fen("r3k2r/8/8/8/8/8/7R/R3K3 w KQkq - 0 1", &pos);
    move = parse_ok("h2h8", &pos);
    zug_position_make(&pos, move, &undo);

    TEST_ASSERT_EQUAL_INT(ZUG_WHITE_ROOK, pos.mailbox[ZUG_SQUARE_H8]);
    TEST_ASSERT_FALSE(zug_bb_test(pos.pieces[ZUG_ROOK] & pos.colors[ZUG_BLACK],
                                  ZUG_SQUARE_H8));
    TEST_ASSERT_EQUAL_HEX8(ZUG_CASTLING_WHITE_KINGSIDE |
                               ZUG_CASTLING_WHITE_QUEENSIDE |
                               ZUG_CASTLING_BLACK_QUEENSIDE,
                           pos.castling_rights);
    TEST_ASSERT_EQUAL_INT(0, pos.halfmove_clock);
    TEST_ASSERT_TRUE(zug_position_is_valid(&pos));
}

static void test_make_king_move_clears_rights(void)
{
    ZugPosition pos;
    ZugUndo undo;
    ZugMove move;

    load_fen("r3k2r/8/8/8/8/8/8/R3K2R w KQkq - 0 1", &pos);
    move = parse_ok("e1e2", &pos);
    zug_position_make(&pos, move, &undo);

    TEST_ASSERT_EQUAL_INT(ZUG_WHITE_KING, pos.mailbox[ZUG_SQUARE_E2]);
    TEST_ASSERT_EQUAL_HEX8(ZUG_CASTLING_BLACK_KINGSIDE |
                               ZUG_CASTLING_BLACK_QUEENSIDE,
                           pos.castling_rights);
    TEST_ASSERT_EQUAL_INT(1, pos.halfmove_clock);
    TEST_ASSERT_TRUE(zug_position_is_valid(&pos));
}

static void test_make_promotions(void)
{
    ZugPosition pos;
    ZugUndo undo;
    ZugMove move;

    load_fen("7k/P7/8/8/8/8/8/7K w - - 0 1", &pos);
    move = parse_ok("a7a8q", &pos);
    zug_position_make(&pos, move, &undo);

    TEST_ASSERT_EQUAL_INT(ZUG_WHITE_QUEEN, pos.mailbox[ZUG_SQUARE_A8]);
    TEST_ASSERT_EQUAL_INT(ZUG_PIECE_NONE, pos.mailbox[ZUG_SQUARE_A7]);
    TEST_ASSERT_FALSE(zug_bb_test(pos.pieces[ZUG_PAWN] & pos.colors[ZUG_WHITE],
                                  ZUG_SQUARE_A8));
    TEST_ASSERT_TRUE(zug_bb_test(pos.pieces[ZUG_QUEEN], ZUG_SQUARE_A8));
    TEST_ASSERT_EQUAL_INT(0, pos.halfmove_clock);
    TEST_ASSERT_EQUAL_INT(1, pos.fullmove_number);
    TEST_ASSERT_EQUAL_INT(ZUG_BLACK, pos.side_to_move);
    TEST_ASSERT_TRUE(zug_position_is_valid(&pos));

    load_fen("n6k/1P6/8/8/8/8/8/7K w - - 0 1", &pos);
    move = parse_ok("b7a8q", &pos);
    zug_position_make(&pos, move, &undo);

    TEST_ASSERT_EQUAL_INT(ZUG_WHITE_QUEEN, pos.mailbox[ZUG_SQUARE_A8]);
    TEST_ASSERT_FALSE(zug_bb_test(
        pos.pieces[ZUG_KNIGHT] & pos.colors[ZUG_BLACK], ZUG_SQUARE_A8));
    TEST_ASSERT_EQUAL_INT(0, pos.halfmove_clock);
    TEST_ASSERT_TRUE(zug_position_is_valid(&pos));
}

/* ---- unmake ---- */

static void test_unmake_round_trip_pairs(void)
{
    for (size_t i = 0; i < COUNT_OF(SWEEP_PAIRS); ++i) {
        ZugPosition original;
        ZugPosition working;
        ZugUndo undo;
        ZugMove move;

        load_fen(SWEEP_PAIRS[i].fen, &original);
        working = original;
        move = parse_ok(SWEEP_PAIRS[i].uci, &working);
        zug_position_make(&working, move, &undo);
        TEST_ASSERT_TRUE(zug_position_is_valid(&working));
        zug_position_unmake(&working, move, &undo);
        assert_positions_equal(&working, &original);
    }
}

static void test_make_unmake_mixed_sweep(void)
{
    for (size_t i = 0; i < COUNT_OF(SWEEP_PAIRS); ++i) {
        ZugPosition original;
        ZugPosition working;
        ZugUndo undo;
        ZugMove move;
        ZugColor mover;
        bool is_capture;

        load_fen(SWEEP_PAIRS[i].fen, &original);
        working = original;
        mover = working.side_to_move;
        move = parse_ok(SWEEP_PAIRS[i].uci, &working);
        TEST_ASSERT_FALSE(zug_move_is_none(move));
        is_capture = zug_move_is_capture(&working, move);
        zug_position_make(&working, move, &undo);
        assert_make_invariants(&working, move, mover);
        /* the undo record's captured piece agrees with
         * zug_move_is_capture on the pre-move position */
        TEST_ASSERT_EQUAL_INT(is_capture ? 1 : 0,
                              undo.captured != ZUG_PIECE_NONE ? 1 : 0);
        TEST_ASSERT_EQUAL_INT(original.en_passant_square,
                              undo.en_passant_square);
        TEST_ASSERT_EQUAL_HEX8(original.castling_rights, undo.castling_rights);
        TEST_ASSERT_EQUAL_INT(original.halfmove_clock, undo.halfmove_clock);
        zug_position_unmake(&working, move, &undo);
        assert_positions_equal(&working, &original);
    }
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_move_encoding_round_trip);
    RUN_TEST(test_move_none_sentinel);
    RUN_TEST(test_move_name_golden);
    RUN_TEST(test_move_name_errors);
    RUN_TEST(test_move_is_capture);
    RUN_TEST(test_parse_startpos_moves);
    RUN_TEST(test_parse_syntax_errors);
    RUN_TEST(test_parse_illegal_moves);
    RUN_TEST(test_parse_specials);
    RUN_TEST(test_make_startpos_e2e4);
    RUN_TEST(test_make_startpos_g1f3);
    RUN_TEST(test_make_black_reply_fullmove);
    RUN_TEST(test_make_pawn_capture_resets_clock);
    RUN_TEST(test_make_en_passant);
    RUN_TEST(test_make_castling);
    RUN_TEST(test_make_rook_leaves_corner);
    RUN_TEST(test_make_capture_corner_rook);
    RUN_TEST(test_make_king_move_clears_rights);
    RUN_TEST(test_make_promotions);
    RUN_TEST(test_unmake_round_trip_pairs);
    RUN_TEST(test_make_unmake_mixed_sweep);
    return UNITY_END();
}
