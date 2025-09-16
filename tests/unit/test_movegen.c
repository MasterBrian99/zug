#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "unity.h"
#include "zug/attacks.h"
#include "zug/bitboard.h"
#include "zug/fen.h"
#include "zug/move.h"
#include "zug/movegen.h"
#include "zug/position.h"
#include "zug/types.h"

#define COUNT_OF(array) (sizeof(array) / sizeof((array)[0]))

#define START_FEN "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"
#define KIWIPETE_FEN                                                           \
    "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1"
#define IN_CHECK_FEN "4k3/8/8/8/8/8/4r3/4K3 w - - 0 1"

/* Positions spanning every move class and both colors. */
static const char *const AGREEMENT_FENS[] = {
    START_FEN,
    KIWIPETE_FEN,
    "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1",
    "rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8",
    "r3k2r/8/8/8/8/8/8/R3K2R w KQkq - 0 1",
    "rnbqkbnr/ppp1pppp/8/3pP3/8/8/PPPP1PPP/RNBQKBNR w KQkq d6 0 3",
    "rnbqkbnr/pppp1ppp/8/8/3pP3/8/PPPP1PPP/RNBQKBNR b KQkq e3 0 3",
    "n3k3/1P6/8/8/8/8/8/4K3 w - - 0 1",
    "rnbqkbnr/pppppppp/8/8/4P3/8/PPPP1PPP/RNBQKBNR b KQkq e3 0 1",
    IN_CHECK_FEN,
};

void setUp(void) {}

void tearDown(void) {}

static void load_fen(const char *fen, ZugPosition *pos)
{
    ZugFenError error = ZUG_FEN_OK;

    TEST_ASSERT_TRUE_MESSAGE(zug_fen_parse(fen, pos, &error), fen);
    TEST_ASSERT_EQUAL_INT(ZUG_FEN_OK, error);
}

static size_t gen_list(const ZugPosition *pos, ZugMove *moves)
{
    return zug_move_gen(pos, moves, ZUG_MOVE_LIST_MAX);
}

static bool move_is_in(const ZugMove *moves, size_t count, ZugMove move)
{
    for (size_t i = 0; i < count; ++i) {
        if (moves[i] == move) {
            return true;
        }
    }
    return false;
}

static ZugMove find_move(const ZugMove *moves, size_t count, const char *name)
{
    for (size_t i = 0; i < count; ++i) {
        char buf[ZUG_MOVE_NAME_SIZE];

        if (zug_move_name(moves[i], buf, sizeof(buf)) >= 0 &&
            strcmp(buf, name) == 0) {
            return moves[i];
        }
    }
    return ZUG_MOVE_NONE;
}

static bool move_name_is_in(const ZugMove *moves, size_t count,
                            const char *name)
{
    return !zug_move_is_none(find_move(moves, count, name));
}

static void assert_move_present(const ZugMove *moves, size_t count,
                                const char *name)
{
    TEST_ASSERT_TRUE_MESSAGE(move_name_is_in(moves, count, name), name);
}

static void assert_move_absent(const ZugMove *moves, size_t count,
                               const char *name)
{
    TEST_ASSERT_FALSE_MESSAGE(move_name_is_in(moves, count, name), name);
}

static void assert_move_kind(const ZugMove *moves, size_t count,
                             const char *name, ZugMoveKind kind)
{
    ZugMove move = find_move(moves, count, name);

    TEST_ASSERT_FALSE_MESSAGE(zug_move_is_none(move), name);
    TEST_ASSERT_EQUAL_INT_MESSAGE(kind, zug_move_kind(move), name);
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

/* True if the king of `color` is attacked by any enemy piece. Composes
 * the shared attack functions only; it is test glue, not engine logic. */
static bool king_in_check(const ZugPosition *pos, ZugColor color)
{
    ZugSquare king_square =
        zug_bb_lsb(pos->colors[color] & pos->pieces[ZUG_KING]);
    ZugBitboard foes = pos->colors[color ^ 1];

    TEST_ASSERT_NOT_EQUAL_INT(ZUG_SQUARE_NONE, king_square);
    while (foes != 0) {
        ZugSquare square = zug_bb_pop_lsb(&foes);
        ZugPiece piece = pos->mailbox[square];

        if (zug_bb_test(zug_attacks_piece(piece, square, pos->occupancy),
                        king_square)) {
            return true;
        }
    }
    return false;
}

/* ---- generator/parser agreement ---- */

static void test_agreement_generated_parses(void)
{
    for (size_t i = 0; i < COUNT_OF(AGREEMENT_FENS); ++i) {
        ZugPosition pos;
        ZugMove moves[ZUG_MOVE_LIST_MAX];
        size_t count;

        load_fen(AGREEMENT_FENS[i], &pos);
        count = gen_list(&pos, moves);

        for (size_t j = 0; j < count; ++j) {
            char name[ZUG_MOVE_NAME_SIZE];
            ZugMove reparsed = ZUG_MOVE_NONE;
            ZugMoveParseError error = ZUG_MOVE_PARSE_OK;

            TEST_ASSERT_TRUE(zug_move_name(moves[j], name, sizeof(name)) >= 0);
            TEST_ASSERT_TRUE_MESSAGE(
                zug_move_parse(name, &pos, &reparsed, &error), name);
            TEST_ASSERT_EQUAL_INT(ZUG_MOVE_PARSE_OK, error);
            TEST_ASSERT_EQUAL_UINT32(moves[j], reparsed);
        }
    }
}

static void test_agreement_exhaustive(void)
{
    static const char *const fens[] = {START_FEN, KIWIPETE_FEN, IN_CHECK_FEN};
    static const char *const letters[] = {"n", "b", "r", "q"};

    for (size_t i = 0; i < COUNT_OF(fens); ++i) {
        ZugPosition pos;
        ZugMove moves[ZUG_MOVE_LIST_MAX];
        size_t count;

        load_fen(fens[i], &pos);
        count = gen_list(&pos, moves);

        for (int from = 0; from < ZUG_SQUARE_COUNT; ++from) {
            for (int to = 0; to < ZUG_SQUARE_COUNT; ++to) {
                int last_rank = (pos.side_to_move == ZUG_WHITE)
                                    ? (int)ZUG_RANK_8
                                    : (int)ZUG_RANK_1;
                int try_letters =
                    zug_square_rank((ZugSquare)to) == last_rank ? 1 : 0;

                for (int l = 0; l <= try_letters; ++l) {
                    char text[6];
                    int written;
                    ZugMove parsed = ZUG_MOVE_NONE;
                    ZugMoveParseError error = ZUG_MOVE_PARSE_OK;

                    written = snprintf(
                        text, sizeof(text), "%c%c%c%c%s",
                        (char)('a' + (int)zug_square_file((ZugSquare)from)),
                        (char)('1' + (int)zug_square_rank((ZugSquare)from)),
                        (char)('a' + (int)zug_square_file((ZugSquare)to)),
                        (char)('1' + (int)zug_square_rank((ZugSquare)to)),
                        try_letters && l > 0 ? letters[l - 1] : "");
                    TEST_ASSERT_EQUAL_INT(4 + (try_letters && l > 0 ? 1 : 0),
                                          written);

                    if (zug_move_parse(text, &pos, &parsed, &error)) {
                        TEST_ASSERT_TRUE_MESSAGE(
                            move_is_in(moves, count, parsed), text);
                    }
                }
            }
        }
    }
}

/* ---- count oracles (depth-1 pseudo-legal == legal perft(1) when the
 * side-to-move king is not in check and no pinned-piece moves exist) ---- */

static void test_count_oracles(void)
{
    static const struct {
        const char *fen;
        size_t expected;
    } oracles[] = {
        {START_FEN, 20},
        {KIWIPETE_FEN, 48},
        /* CPW Position 3: the b5 pawn blocks the h5 rook's rank-5 ray,
         * so the king on a5 is not in check; but the pawn is pinned,
         * and b5b6 opens the ray. Pseudo-legal generation therefore
         * yields 16 (14 legal perft(1) + b5b6 + a5b6, both excluded
         * only by king safety, which lives in zug/legal.h). */
        {"8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1", 16},
        {"rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8", 44},
        {"r3k2r/8/8/8/8/8/8/R3K2R w KQkq - 0 1", 26},
    };

    for (size_t i = 0; i < COUNT_OF(oracles); ++i) {
        ZugPosition pos;
        ZugMove moves[ZUG_MOVE_LIST_MAX];
        size_t count;

        load_fen(oracles[i].fen, &pos);
        TEST_ASSERT_FALSE_MESSAGE(
            king_in_check(&pos, pos.side_to_move),
            "count oracles require the side-to-move king not in check");
        count = gen_list(&pos, moves);
        TEST_ASSERT_EQUAL_UINT64_MESSAGE((uint64_t)oracles[i].expected,
                                         (uint64_t)count, oracles[i].fen);
    }
}

/* CPW Position 3: the white king on a5 is not in check (the b5 pawn
 * blocks the h5 rook's rank-5 ray), yet pseudo-legal over-counts the
 * legal perft(1) of 14: b5b6 opens the rook's ray onto the king, and
 * a5b6 walks into the c7 pawn's attack. Both are excluded only by king
 * safety (zug/legal.h), so the generator must produce 16 and the two moves
 * must be present. */
static void test_cpw3_pinned_pawn_over_count(void)
{
    ZugPosition pos;
    ZugMove moves[ZUG_MOVE_LIST_MAX];
    size_t count;

    load_fen("8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1", &pos);
    TEST_ASSERT_FALSE(king_in_check(&pos, pos.side_to_move));

    count = gen_list(&pos, moves);
    TEST_ASSERT_EQUAL_UINT64(16, (uint64_t)count);

    /* The two king-safety-excluded moves are generated (pseudo-legal). */
    assert_move_present(moves, count, "b5b6");
    assert_move_present(moves, count, "a5b6");

    /* All 14 legal moves are generated too. */
    assert_move_present(moves, count, "a5a4");
    assert_move_present(moves, count, "a5a6");
    assert_move_present(moves, count, "b4a4");
    assert_move_present(moves, count, "b4c4");
    assert_move_present(moves, count, "b4d4");
    assert_move_present(moves, count, "b4e4");
    assert_move_present(moves, count, "b4f4");
    assert_move_present(moves, count, "b4b3");
    assert_move_present(moves, count, "b4b2");
    assert_move_present(moves, count, "b4b1");
    assert_move_present(moves, count, "e2e3");
    assert_move_present(moves, count, "e2e4");
    assert_move_present(moves, count, "g2g3");
    assert_move_present(moves, count, "g2g4");
}

/* ---- exact startpos list ---- */ static void test_startpos_exact_list(void)
{
    static const char *const expected[] = {
        "a2a3", "a2a4", "b2b3", "b2b4", "c2c3", "c2c4", "d2d3",
        "d2d4", "e2e3", "e2e4", "f2f3", "f2f4", "g2g3", "g2g4",
        "h2h3", "h2h4", "b1a3", "b1c3", "g1f3", "g1h3",
    };
    ZugPosition pos;
    ZugMove moves[ZUG_MOVE_LIST_MAX];
    size_t count;

    zug_position_startpos(&pos);
    count = gen_list(&pos, moves);

    TEST_ASSERT_EQUAL_UINT64((uint64_t)COUNT_OF(expected), (uint64_t)count);
    for (size_t i = 0; i < count; ++i) {
        char name[ZUG_MOVE_NAME_SIZE];

        TEST_ASSERT_TRUE(zug_move_name(moves[i], name, sizeof(name)) >= 0);
        TEST_ASSERT_EQUAL_STRING_MESSAGE(expected[i], name, expected[i]);
    }
}

/* ---- promotions ---- */

static void test_promotions(void)
{
    static const char *const expected_names[] = {
        "b7a8n", "b7a8b", "b7a8r", "b7a8q", "b7b8n", "b7b8b", "b7b8r", "b7b8q",
    };
    static const ZugPieceType expected_pieces[] = {
        ZUG_KNIGHT, ZUG_BISHOP, ZUG_ROOK, ZUG_QUEEN,
        ZUG_KNIGHT, ZUG_BISHOP, ZUG_ROOK, ZUG_QUEEN,
    };
    ZugPosition pos;
    ZugMove moves[ZUG_MOVE_LIST_MAX];
    size_t count;
    size_t promotion_count = 0;

    /* The white pawn on b7 can push-promote to b8 and capture-promote on
     * the black knight on a8: eight promotion moves in total. */
    load_fen("n3k3/1P6/8/8/8/8/8/4K3 w - - 0 1", &pos);
    count = gen_list(&pos, moves);

    for (size_t i = 0; i < count; ++i) {
        if (zug_move_kind(moves[i]) == ZUG_MOVE_KIND_PROMOTION) {
            char name[ZUG_MOVE_NAME_SIZE];

            TEST_ASSERT_TRUE(zug_move_name(moves[i], name, sizeof(name)) >= 0);
            TEST_ASSERT_EQUAL_STRING_MESSAGE(expected_names[promotion_count],
                                             name,
                                             expected_names[promotion_count]);
            TEST_ASSERT_EQUAL_INT(expected_pieces[promotion_count],
                                  zug_move_promotion(moves[i]));
            if (promotion_count < 4) {
                TEST_ASSERT_EQUAL_INT(ZUG_SQUARE_A8, zug_move_to(moves[i]));
                TEST_ASSERT_EQUAL_INT(ZUG_SQUARE_B7, zug_move_from(moves[i]));
            } else {
                TEST_ASSERT_EQUAL_INT(ZUG_SQUARE_B8, zug_move_to(moves[i]));
                TEST_ASSERT_EQUAL_INT(ZUG_SQUARE_B7, zug_move_from(moves[i]));
            }
            ++promotion_count;
        }
    }
    TEST_ASSERT_EQUAL_UINT64((uint64_t)COUNT_OF(expected_names),
                             (uint64_t)promotion_count);
}

/* ---- en passant ---- */

static void test_en_passant(void)
{
    ZugPosition pos;
    ZugMove moves[ZUG_MOVE_LIST_MAX];
    size_t count;
    size_t ep_count = 0;

    load_fen("rnbqkbnr/ppp1pppp/8/3pP3/8/8/PPPP1PPP/RNBQKBNR w KQkq d6 0 3",
             &pos);
    count = gen_list(&pos, moves);
    for (size_t i = 0; i < count; ++i) {
        char name[ZUG_MOVE_NAME_SIZE];

        TEST_ASSERT_TRUE(zug_move_name(moves[i], name, sizeof(name)) >= 0);
        if (zug_move_kind(moves[i]) == ZUG_MOVE_KIND_EN_PASSANT) {
            TEST_ASSERT_EQUAL_STRING("e5d6", name);
            ++ep_count;
        }
    }
    TEST_ASSERT_EQUAL_UINT64(1, (uint64_t)ep_count);

    load_fen("rnbqkbnr/pppp1ppp/8/8/3pP3/8/PPPP1PPP/RNBQKBNR b KQkq e3 0 3",
             &pos);
    count = gen_list(&pos, moves);
    ep_count = 0;
    for (size_t i = 0; i < count; ++i) {
        char name[ZUG_MOVE_NAME_SIZE];

        TEST_ASSERT_TRUE(zug_move_name(moves[i], name, sizeof(name)) >= 0);
        if (zug_move_kind(moves[i]) == ZUG_MOVE_KIND_EN_PASSANT) {
            TEST_ASSERT_EQUAL_STRING("d4e3", name);
            ++ep_count;
        }
    }
    TEST_ASSERT_EQUAL_UINT64(1, (uint64_t)ep_count);
}

/* ---- castling ---- */

static void test_castling(void)
{
    ZugPosition pos;
    ZugMove moves[ZUG_MOVE_LIST_MAX];
    size_t count;

    load_fen("r3k2r/8/8/8/8/8/8/R3K2R w KQkq - 0 1", &pos);
    count = gen_list(&pos, moves);
    assert_move_kind(moves, count, "e1g1", ZUG_MOVE_KIND_CASTLING);
    assert_move_kind(moves, count, "e1c1", ZUG_MOVE_KIND_CASTLING);

    load_fen("r3k2r/8/8/8/8/8/8/R3K2R w - - 0 1", &pos);
    count = gen_list(&pos, moves);
    assert_move_absent(moves, count, "e1g1");
    assert_move_absent(moves, count, "e1c1");

    load_fen("r3k2r/8/8/8/8/8/8/R2QK2R w KQkq - 0 1", &pos);
    count = gen_list(&pos, moves);
    assert_move_present(moves, count, "e1g1");
    assert_move_absent(moves, count, "e1c1");

    load_fen("4k3/8/8/8/8/8/8/4K2R w KQkq - 0 1", &pos);
    count = gen_list(&pos, moves);
    assert_move_absent(moves, count, "e1c1");

    load_fen("r3k2r/8/8/8/8/8/8/R3K2R b KQkq - 0 1", &pos);
    count = gen_list(&pos, moves);
    assert_move_kind(moves, count, "e8g8", ZUG_MOVE_KIND_CASTLING);
    assert_move_kind(moves, count, "e8c8", ZUG_MOVE_KIND_CASTLING);
}

/* ---- double push ---- */

static void test_double_push(void)
{
    ZugPosition pos;
    ZugMove moves[ZUG_MOVE_LIST_MAX];
    size_t count;

    /* A pawn on rank 3 never generates a double push. */
    load_fen("4k3/8/8/8/8/4P3/8/4K3 w - - 0 1", &pos);
    count = gen_list(&pos, moves);
    assert_move_present(moves, count, "e3e4");
    assert_move_absent(moves, count, "e3e5");
    for (size_t i = 0; i < count; ++i) {
        TEST_ASSERT_NOT_EQUAL_INT(ZUG_MOVE_KIND_DOUBLE_PUSH,
                                  zug_move_kind(moves[i]));
    }

    /* Home rank, skipped and destination squares empty: double push. */
    load_fen("4k3/8/8/8/8/8/4P3/4K3 w - - 0 1", &pos);
    count = gen_list(&pos, moves);
    assert_move_kind(moves, count, "e2e3", ZUG_MOVE_KIND_QUIET);
    assert_move_kind(moves, count, "e2e4", ZUG_MOVE_KIND_DOUBLE_PUSH);

    /* Home rank, double-push destination occupied: only the single
     * push. (When instead the skipped square is occupied, the single
     * push is blocked too -- its destination is that square.) */
    load_fen("4k3/8/8/8/4p3/8/4P3/4K3 w - - 0 1", &pos);
    count = gen_list(&pos, moves);
    assert_move_kind(moves, count, "e2e3", ZUG_MOVE_KIND_QUIET);
    assert_move_absent(moves, count, "e2e4");
}

/* ---- both colors ---- */

static void test_both_colors(void)
{
    ZugPosition pos;
    ZugMove moves[ZUG_MOVE_LIST_MAX];
    size_t count;

    zug_position_startpos(&pos);
    TEST_ASSERT_EQUAL_INT(ZUG_WHITE, pos.side_to_move);
    count = gen_list(&pos, moves);
    TEST_ASSERT_EQUAL_UINT64(20, (uint64_t)count);

    load_fen("rnbqkbnr/pppppppp/8/8/4P3/8/PPPP1PPP/RNBQKBNR b KQkq e3 0 1",
             &pos);
    TEST_ASSERT_EQUAL_INT(ZUG_BLACK, pos.side_to_move);
    count = gen_list(&pos, moves);
    TEST_ASSERT_EQUAL_UINT64(20, (uint64_t)count);
}

/* ---- self-capture filter and ZUG_MOVE_NONE ---- */

static void test_self_capture_filtered(void)
{
    for (size_t i = 0; i < COUNT_OF(AGREEMENT_FENS); ++i) {
        ZugPosition pos;
        ZugMove moves[ZUG_MOVE_LIST_MAX];
        size_t count;
        ZugColor mover;

        load_fen(AGREEMENT_FENS[i], &pos);
        mover = pos.side_to_move;
        count = gen_list(&pos, moves);

        for (size_t j = 0; j < count; ++j) {
            ZugPiece at_to = pos.mailbox[zug_move_to(moves[j])];

            TEST_ASSERT_TRUE(at_to == ZUG_PIECE_NONE ||
                             zug_piece_color(at_to) != mover);
        }
    }
}

static void test_no_none(void)
{
    for (size_t i = 0; i < COUNT_OF(AGREEMENT_FENS); ++i) {
        ZugPosition pos;
        ZugMove moves[ZUG_MOVE_LIST_MAX];
        size_t count;

        load_fen(AGREEMENT_FENS[i], &pos);
        count = gen_list(&pos, moves);

        TEST_ASSERT_TRUE(count > 0);
        for (size_t j = 0; j < count; ++j) {
            TEST_ASSERT_FALSE(zug_move_is_none(moves[j]));
        }
    }
}

/* ---- make/unmake stability ---- */

static void test_make_unmake_stability(void)
{
    for (size_t i = 0; i < COUNT_OF(AGREEMENT_FENS); ++i) {
        ZugPosition original;
        ZugPosition working;
        ZugMove moves[ZUG_MOVE_LIST_MAX];
        size_t count;

        load_fen(AGREEMENT_FENS[i], &original);
        working = original;
        count = gen_list(&working, moves);

        for (size_t j = 0; j < count; ++j) {
            ZugUndo undo;

            zug_position_make(&working, moves[j], &undo);
            TEST_ASSERT_TRUE(zug_position_is_valid(&working));
            zug_position_unmake(&working, moves[j], &undo);
        }
        assert_positions_equal(&working, &original);
    }
}

/* ---- determinism ---- */

static void test_determinism(void)
{
    for (size_t i = 0; i < COUNT_OF(AGREEMENT_FENS); ++i) {
        ZugPosition pos;
        ZugMove first[ZUG_MOVE_LIST_MAX];
        ZugMove second[ZUG_MOVE_LIST_MAX];
        size_t first_count;
        size_t second_count;

        load_fen(AGREEMENT_FENS[i], &pos);
        first_count = gen_list(&pos, first);
        second_count = gen_list(&pos, second);

        TEST_ASSERT_EQUAL_UINT64((uint64_t)first_count, (uint64_t)second_count);
        TEST_ASSERT_EQUAL_MEMORY(first, second, first_count * sizeof(ZugMove));
    }
}

/* ---- truncation ---- */

static void test_truncation(void)
{
    ZugPosition pos;
    ZugMove full[ZUG_MOVE_LIST_MAX];
    ZugMove truncated[4];
    size_t full_count;
    size_t truncated_count;

    zug_position_startpos(&pos);

    full_count = gen_list(&pos, full);
    TEST_ASSERT_EQUAL_UINT64(20, (uint64_t)full_count);

    truncated_count = zug_move_gen(&pos, truncated, 0);
    TEST_ASSERT_EQUAL_UINT64(0, (uint64_t)truncated_count);

    truncated_count = zug_move_gen(&pos, truncated, 4);
    TEST_ASSERT_EQUAL_UINT64(4, (uint64_t)truncated_count);
    for (int i = 0; i < 4; ++i) {
        TEST_ASSERT_EQUAL_UINT32(full[i], truncated[i]);
    }
}

/* ---- in-check position: pseudo-legal over-counts, legality deferred ---- */

static void test_in_check_position(void)
{
    ZugPosition pos;
    ZugMove moves[ZUG_MOVE_LIST_MAX];
    size_t count;

    load_fen(IN_CHECK_FEN, &pos);
    TEST_ASSERT_TRUE(king_in_check(&pos, pos.side_to_move));

    count = gen_list(&pos, moves);
    /* King-only position: the five king moves to d1, d2, e2, f1, f2. */
    TEST_ASSERT_EQUAL_UINT64(5, (uint64_t)count);

    /* The three legal escapes (d2 and f2 stay on the checking rook's
     * rank-2 ray): all are generated. */
    assert_move_present(moves, count, "e1d1");
    assert_move_present(moves, count, "e1e2");
    assert_move_present(moves, count, "e1f1");

    /* The two non-evasion moves are generated too: pseudo-legal
     * over-counts in check, so the generator's count (5) exceeds the
     * legal escape count (3). */
    TEST_ASSERT_TRUE(count > 3);
    assert_move_present(moves, count, "e1d2");
    assert_move_present(moves, count, "e1f2");

    /* Every generated move still parses. */
    for (size_t i = 0; i < count; ++i) {
        char name[ZUG_MOVE_NAME_SIZE];
        ZugMove reparsed = ZUG_MOVE_NONE;
        ZugMoveParseError error = ZUG_MOVE_PARSE_OK;

        TEST_ASSERT_TRUE(zug_move_name(moves[i], name, sizeof(name)) >= 0);
        TEST_ASSERT_TRUE(zug_move_parse(name, &pos, &reparsed, &error));
        TEST_ASSERT_EQUAL_UINT32(moves[i], reparsed);
    }
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_agreement_generated_parses);
    RUN_TEST(test_agreement_exhaustive);
    RUN_TEST(test_count_oracles);
    RUN_TEST(test_cpw3_pinned_pawn_over_count);
    RUN_TEST(test_startpos_exact_list);
    RUN_TEST(test_promotions);
    RUN_TEST(test_en_passant);
    RUN_TEST(test_castling);
    RUN_TEST(test_double_push);
    RUN_TEST(test_both_colors);
    RUN_TEST(test_self_capture_filtered);
    RUN_TEST(test_no_none);
    RUN_TEST(test_make_unmake_stability);
    RUN_TEST(test_determinism);
    RUN_TEST(test_truncation);
    RUN_TEST(test_in_check_position);
    return UNITY_END();
}
