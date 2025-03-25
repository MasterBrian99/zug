#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "unity.h"
#include "zug/attacks.h"
#include "zug/bitboard.h"
#include "zug/fen.h"
#include "zug/legal.h"
#include "zug/move.h"
#include "zug/movegen.h"
#include "zug/position.h"
#include "zug/types.h"

#define COUNT_OF(array) (sizeof(array) / sizeof((array)[0]))

#define START_FEN "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"
#define KIWIPETE_FEN                                                           \
    "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1"
#define CPW3_FEN "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1"
#define EP_DISCOVERED_CHECK_FEN "4k3/8/8/KPp4r/8/8/8/8 w - c6 0 1"

/* Positions spanning every move class, both colors, pins, en passant,
 * promotions, and every castling-safety case. */
static const char *const AGREEMENT_FENS[] = {
    START_FEN,
    KIWIPETE_FEN,
    CPW3_FEN,
    "rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8",
    "r3k2r/8/8/8/8/8/8/R3K2R w KQkq - 0 1",
    "rnbqkbnr/ppp1pppp/8/3pP3/8/8/PPPP1PPP/RNBQKBNR w KQkq d6 0 3",
    "rnbqkbnr/pppp1ppp/8/8/3pP3/8/PPPP1PPP/RNBQKBNR b KQkq e3 0 3",
    "n3k3/1P6/8/8/8/8/8/4K3 w - - 0 1",
    "rnbqkbnr/pppppppp/8/8/4P3/8/PPPP1PPP/RNBQKBNR b KQkq e3 0 1",
    "4k3/8/8/8/8/8/4r3/4K3 w - - 0 1",
    EP_DISCOVERED_CHECK_FEN,
    /* castling through/into/out of check, both colors */
    "4kr2/8/8/8/8/8/8/R3K2R w KQkq - 0 1",
    "4k1r1/8/8/8/8/8/8/R3K2R w KQkq - 0 1",
    "4k3/8/8/8/8/8/4r3/R3K2R w KQkq - 0 1",
    "r3k2r/8/8/8/8/8/5R2/4K3 b kq - 0 1",
    "r3k2r/8/8/8/8/8/6R1/4K3 b kq - 0 1",
    "r3k2r/4R3/8/8/8/8/8/4K3 b kq - 0 1",
    "r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1",
    "r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10",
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

static size_t legal_list(const ZugPosition *pos, ZugMove *moves)
{
    return zug_move_gen_legal(pos, moves, ZUG_MOVE_LIST_MAX);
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

/* Parse a UCI name and assert it is pseudo-legal in pos. Returns the
 * parsed move. */
static ZugMove parse_pseudo(const ZugPosition *pos, const char *name)
{
    ZugMove move = ZUG_MOVE_NONE;
    ZugMoveParseError error = ZUG_MOVE_PARSE_OK;

    TEST_ASSERT_TRUE_MESSAGE(zug_move_parse(name, pos, &move, &error), name);
    TEST_ASSERT_EQUAL_INT(ZUG_MOVE_PARSE_OK, error);
    return move;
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

/* Independent square-attack test for the canonical probe: composes the
 * shared attack functions directly, so it does not use
 * zug_position_square_attacked under test. */
static bool probe_square_attacked(const ZugPosition *pos, ZugSquare square,
                                  ZugColor by_color)
{
    ZugBitboard attackers = pos->colors[by_color];

    while (attackers != 0) {
        ZugSquare from = zug_bb_pop_lsb(&attackers);
        ZugPiece piece = pos->mailbox[from];

        if (zug_bb_test(zug_attacks_piece(piece, from, pos->occupancy),
                        square)) {
            return true;
        }
    }
    return false;
}

/* The canonical legality definition: make the move, the
 * mover's king is not attacked by the enemy afterwards, unmake;
 * castling additionally requires the king's start, pass-over, and
 * destination squares to be unattacked in the PRE-move position. */
static bool probe_is_legal(const ZugPosition *pos, ZugMove move)
{
    ZugColor mover = pos->side_to_move;
    ZugColor foe = (ZugColor)(mover ^ 1);
    ZugSquare king_square;
    bool king_safe;
    ZugPosition after;
    ZugUndo undo;

    if (zug_move_kind(move) == ZUG_MOVE_KIND_CASTLING) {
        ZugSquare home = (mover == ZUG_WHITE) ? ZUG_SQUARE_E1 : ZUG_SQUARE_E8;
        ZugSquare through =
            (zug_square_file(zug_move_to(move)) == ZUG_FILE_G)
                ? zug_square_make(ZUG_FILE_F, zug_square_rank(home))
                : zug_square_make(ZUG_FILE_D, zug_square_rank(home));

        if (probe_square_attacked(pos, home, foe) ||
            probe_square_attacked(pos, through, foe) ||
            probe_square_attacked(pos, zug_move_to(move), foe)) {
            return false;
        }
    }

    after = *pos;
    zug_position_make(&after, move, &undo);
    king_square = zug_bb_lsb(after.colors[mover] & after.pieces[ZUG_KING]);
    TEST_ASSERT_NOT_EQUAL_INT(ZUG_SQUARE_NONE, king_square);
    king_safe = !probe_square_attacked(&after, king_square, foe);
    zug_position_unmake(&after, move, &undo);
    return king_safe;
}

/* ---- zug_position_square_attacked goldens ---- */

/* Black rook h1 against the white king on e1: the rank-1 ray is
 * blocked by the king at e1 (blocker-inclusive: e1 itself is
 * attacked, everything west of it is not). The h-file is clear. */
static void test_square_attacked_rook_blocker(void)
{
    ZugPosition pos;

    load_fen("4k3/8/8/8/8/8/8/4K2r w - - 0 1", &pos);

    TEST_ASSERT_TRUE(
        zug_position_square_attacked(&pos, ZUG_SQUARE_E1, ZUG_BLACK));
    TEST_ASSERT_TRUE(
        zug_position_square_attacked(&pos, ZUG_SQUARE_F1, ZUG_BLACK));
    TEST_ASSERT_TRUE(
        zug_position_square_attacked(&pos, ZUG_SQUARE_G1, ZUG_BLACK));
    /* h-file, clear ray to the edge */
    TEST_ASSERT_TRUE(
        zug_position_square_attacked(&pos, ZUG_SQUARE_H2, ZUG_BLACK));
    TEST_ASSERT_TRUE(
        zug_position_square_attacked(&pos, ZUG_SQUARE_H8, ZUG_BLACK));
    /* behind the blocker: not attacked by the rook */
    TEST_ASSERT_FALSE(
        zug_position_square_attacked(&pos, ZUG_SQUARE_D1, ZUG_BLACK));
    TEST_ASSERT_FALSE(
        zug_position_square_attacked(&pos, ZUG_SQUARE_A1, ZUG_BLACK));
    /* off the rook's files */
    TEST_ASSERT_FALSE(
        zug_position_square_attacked(&pos, ZUG_SQUARE_E2, ZUG_BLACK));

    /* d1 is attacked only by the white king (same color): the function
     * reports the white attack, not a black one. */
    TEST_ASSERT_TRUE(
        zug_position_square_attacked(&pos, ZUG_SQUARE_D1, ZUG_WHITE));
}

/* Black rook h1 with a clear rank 1 (white king off it): every rank-1
 * square and the whole h-file. */
static void test_square_attacked_rook_clear_ray(void)
{
    ZugPosition pos;

    load_fen("4k3/8/8/8/8/8/4K3/7r w - - 0 1", &pos);

    TEST_ASSERT_TRUE(
        zug_position_square_attacked(&pos, ZUG_SQUARE_E1, ZUG_BLACK));
    TEST_ASSERT_TRUE(
        zug_position_square_attacked(&pos, ZUG_SQUARE_D1, ZUG_BLACK));
    TEST_ASSERT_TRUE(
        zug_position_square_attacked(&pos, ZUG_SQUARE_F1, ZUG_BLACK));
    TEST_ASSERT_TRUE(
        zug_position_square_attacked(&pos, ZUG_SQUARE_G1, ZUG_BLACK));
    TEST_ASSERT_TRUE(
        zug_position_square_attacked(&pos, ZUG_SQUARE_A1, ZUG_BLACK));
    TEST_ASSERT_FALSE(
        zug_position_square_attacked(&pos, ZUG_SQUARE_E2, ZUG_BLACK));
}

/* A blocker of either color stops a slider's ray: a white knight on e1
 * blocks the h1 rook, and a piece behind the blocker (white rook d1)
 * is not attacked. */
static void test_square_attacked_rook_own_blocker(void)
{
    ZugPosition pos;

    load_fen("4k3/8/8/8/8/8/4K3/3RN2r w - - 0 1", &pos);

    TEST_ASSERT_TRUE(
        zug_position_square_attacked(&pos, ZUG_SQUARE_E1, ZUG_BLACK));
    TEST_ASSERT_TRUE(
        zug_position_square_attacked(&pos, ZUG_SQUARE_F1, ZUG_BLACK));
    TEST_ASSERT_FALSE(
        zug_position_square_attacked(&pos, ZUG_SQUARE_D1, ZUG_BLACK));
    TEST_ASSERT_FALSE(
        zug_position_square_attacked(&pos, ZUG_SQUARE_A1, ZUG_BLACK));
}

static void test_square_attacked_pawns(void)
{
    ZugPosition pos;

    /* White pawn e4: capture attacks d5 and f5 only; e5 (push) and d4
     * are not attacked. */
    load_fen("4k3/8/8/8/4P3/8/8/4K3 w - - 0 1", &pos);
    TEST_ASSERT_TRUE(
        zug_position_square_attacked(&pos, ZUG_SQUARE_D5, ZUG_WHITE));
    TEST_ASSERT_TRUE(
        zug_position_square_attacked(&pos, ZUG_SQUARE_F5, ZUG_WHITE));
    TEST_ASSERT_FALSE(
        zug_position_square_attacked(&pos, ZUG_SQUARE_E5, ZUG_WHITE));
    TEST_ASSERT_FALSE(
        zug_position_square_attacked(&pos, ZUG_SQUARE_D4, ZUG_WHITE));

    /* Black pawn e5: capture attacks d4 and f4. */
    load_fen("4k3/8/8/4p3/8/8/8/4K3 w - - 0 1", &pos);
    TEST_ASSERT_TRUE(
        zug_position_square_attacked(&pos, ZUG_SQUARE_D4, ZUG_BLACK));
    TEST_ASSERT_TRUE(
        zug_position_square_attacked(&pos, ZUG_SQUARE_F4, ZUG_BLACK));
    TEST_ASSERT_FALSE(
        zug_position_square_attacked(&pos, ZUG_SQUARE_E4, ZUG_BLACK));
}

static void test_square_attacked_knight_king(void)
{
    ZugPosition pos;

    /* White knight e4. */
    load_fen("4k3/8/8/8/4N3/8/8/4K3 w - - 0 1", &pos);
    TEST_ASSERT_TRUE(
        zug_position_square_attacked(&pos, ZUG_SQUARE_D6, ZUG_WHITE));
    TEST_ASSERT_TRUE(
        zug_position_square_attacked(&pos, ZUG_SQUARE_F6, ZUG_WHITE));
    TEST_ASSERT_TRUE(
        zug_position_square_attacked(&pos, ZUG_SQUARE_C5, ZUG_WHITE));
    TEST_ASSERT_TRUE(
        zug_position_square_attacked(&pos, ZUG_SQUARE_G3, ZUG_WHITE));
    TEST_ASSERT_TRUE(
        zug_position_square_attacked(&pos, ZUG_SQUARE_D2, ZUG_WHITE));
    TEST_ASSERT_TRUE(
        zug_position_square_attacked(&pos, ZUG_SQUARE_F2, ZUG_WHITE));
    TEST_ASSERT_FALSE(
        zug_position_square_attacked(&pos, ZUG_SQUARE_E5, ZUG_WHITE));

    /* White king e4: the eight adjacent squares. */
    load_fen("4k3/8/8/8/4K3/8/8/8 w - - 0 1", &pos);
    TEST_ASSERT_TRUE(
        zug_position_square_attacked(&pos, ZUG_SQUARE_D3, ZUG_WHITE));
    TEST_ASSERT_TRUE(
        zug_position_square_attacked(&pos, ZUG_SQUARE_E3, ZUG_WHITE));
    TEST_ASSERT_TRUE(
        zug_position_square_attacked(&pos, ZUG_SQUARE_F3, ZUG_WHITE));
    TEST_ASSERT_TRUE(
        zug_position_square_attacked(&pos, ZUG_SQUARE_D4, ZUG_WHITE));
    TEST_ASSERT_TRUE(
        zug_position_square_attacked(&pos, ZUG_SQUARE_F4, ZUG_WHITE));
    TEST_ASSERT_TRUE(
        zug_position_square_attacked(&pos, ZUG_SQUARE_D5, ZUG_WHITE));
    TEST_ASSERT_TRUE(
        zug_position_square_attacked(&pos, ZUG_SQUARE_E5, ZUG_WHITE));
    TEST_ASSERT_TRUE(
        zug_position_square_attacked(&pos, ZUG_SQUARE_F5, ZUG_WHITE));
    TEST_ASSERT_FALSE(
        zug_position_square_attacked(&pos, ZUG_SQUARE_E6, ZUG_WHITE));
}

/* ---- pin cases ---- */

/* CPW Position 3: the b5 pawn is pinned against the h5 rook. b5b6
 * opens the rook's rank-5 ray onto the king on a5, and a5b6 walks into
 * the c7 pawn's attack. Both are pseudo-legal but illegal; all 14
 * published legal moves pass the filter. */
static void test_cpw3_pinned_pawn(void)
{
    ZugPosition pos;
    ZugMove moves[ZUG_MOVE_LIST_MAX];
    size_t count;
    static const char *const legal_moves[] = {
        "a5a4", "a5a6", "b4a4", "b4c4", "b4d4", "b4e4", "b4f4",
        "b4b3", "b4b2", "b4b1", "e2e3", "e2e4", "g2g3", "g2g4",
    };

    load_fen(CPW3_FEN, &pos);

    TEST_ASSERT_FALSE(zug_move_is_legal(&pos, parse_pseudo(&pos, "b5b6")));
    TEST_ASSERT_FALSE(zug_move_is_legal(&pos, parse_pseudo(&pos, "a5b6")));

    for (size_t i = 0; i < COUNT_OF(legal_moves); ++i) {
        TEST_ASSERT_TRUE_MESSAGE(
            zug_move_is_legal(&pos, parse_pseudo(&pos, legal_moves[i])),
            legal_moves[i]);
    }

    count = legal_list(&pos, moves);
    TEST_ASSERT_EQUAL_UINT64(14, (uint64_t)count);
    assert_move_absent(moves, count, "b5b6");
    assert_move_absent(moves, count, "a5b6");
}

/* In check with only the king: the three escapes are legal, the two
 * non-evasions (which stay on the checking rook's rank-2 ray) are
 * not. */
static void test_pinned_piece_in_check(void)
{
    ZugPosition pos;
    ZugMove moves[ZUG_MOVE_LIST_MAX];
    size_t count;

    load_fen("4k3/8/8/8/8/8/4r3/4K3 w - - 0 1", &pos);

    TEST_ASSERT_TRUE(zug_move_is_legal(&pos, parse_pseudo(&pos, "e1d1")));
    TEST_ASSERT_TRUE(zug_move_is_legal(&pos, parse_pseudo(&pos, "e1f1")));
    TEST_ASSERT_TRUE(zug_move_is_legal(&pos, parse_pseudo(&pos, "e1e2")));
    TEST_ASSERT_FALSE(zug_move_is_legal(&pos, parse_pseudo(&pos, "e1d2")));
    TEST_ASSERT_FALSE(zug_move_is_legal(&pos, parse_pseudo(&pos, "e1f2")));

    count = legal_list(&pos, moves);
    TEST_ASSERT_EQUAL_UINT64(3, (uint64_t)count);
    assert_move_present(moves, count, "e1d1");
    assert_move_present(moves, count, "e1f1");
    assert_move_present(moves, count, "e1e2");
}

/* Not in check, king on d1: the e2 rook pins nothing on the king, but
 * its rank-2 and e-file rays still cut the king's moves. Kxe2 is legal
 * while nothing defends e2, illegal when a black knight on g3 guards
 * it. */
static void test_pinned_piece_not_in_check(void)
{
    ZugPosition pos;
    ZugMove moves[ZUG_MOVE_LIST_MAX];
    size_t count;

    load_fen("4k3/8/8/8/8/8/4r3/3K4 w - - 0 1", &pos);

    TEST_ASSERT_TRUE(zug_move_is_legal(&pos, parse_pseudo(&pos, "d1c1")));
    TEST_ASSERT_TRUE(zug_move_is_legal(&pos, parse_pseudo(&pos, "d1e2")));
    TEST_ASSERT_FALSE(zug_move_is_legal(&pos, parse_pseudo(&pos, "d1e1")));
    TEST_ASSERT_FALSE(zug_move_is_legal(&pos, parse_pseudo(&pos, "d1d2")));
    TEST_ASSERT_FALSE(zug_move_is_legal(&pos, parse_pseudo(&pos, "d1c2")));

    count = legal_list(&pos, moves);
    TEST_ASSERT_EQUAL_UINT64(2, (uint64_t)count);

    /* The g3 knight guards e2: the capture becomes illegal, d1c1 stays. */
    load_fen("4k3/8/8/8/8/6n1/4r3/3K4 w - - 0 1", &pos);
    TEST_ASSERT_FALSE(zug_move_is_legal(&pos, parse_pseudo(&pos, "d1e2")));
    TEST_ASSERT_TRUE(zug_move_is_legal(&pos, parse_pseudo(&pos, "d1c1")));
    count = legal_list(&pos, moves);
    TEST_ASSERT_EQUAL_UINT64(1, (uint64_t)count);
    assert_move_present(moves, count, "d1c1");
}

/* ---- en-passant discovered check (the famous perft bug) ---- */

/* The white pawn on b5 captures the c5 pawn en passant; both vacate
 * rank 5, opening the h5 rook's ray onto the king on a5. Pseudo-legal
 * (zug_move_parse accepts b5c6), but illegal: only the make-then-check
 * probe sees the post-move occupancy. */
static void test_en_passant_discovered_check(void)
{
    ZugPosition pos;
    ZugMove moves[ZUG_MOVE_LIST_MAX];
    size_t pseudo_count;
    size_t legal_count;

    load_fen(EP_DISCOVERED_CHECK_FEN, &pos);

    TEST_ASSERT_FALSE(
        zug_position_square_attacked(&pos, ZUG_SQUARE_A5, ZUG_BLACK));
    TEST_ASSERT_FALSE(zug_move_is_legal(&pos, parse_pseudo(&pos, "b5c6")));

    pseudo_count = gen_list(&pos, moves);
    assert_move_present(moves, pseudo_count, "b5c6");

    legal_count = legal_list(&pos, moves);
    assert_move_absent(moves, legal_count, "b5c6");

    /* The b5 pawn still blocks the rook after b5b6 (the c5 pawn does),
     * so the push is legal. */
    TEST_ASSERT_TRUE(zug_move_is_legal(&pos, parse_pseudo(&pos, "b5b6")));
}

/* ---- castling legality ---- */

static void test_castling_both_legal(void)
{
    ZugPosition pos;

    load_fen("r3k2r/8/8/8/8/8/8/R3K2R w KQkq - 0 1", &pos);
    TEST_ASSERT_TRUE(zug_move_is_legal(&pos, parse_pseudo(&pos, "e1g1")));
    TEST_ASSERT_TRUE(zug_move_is_legal(&pos, parse_pseudo(&pos, "e1c1")));
}

/* Castling through check: the black rook on f8 attacks f1, the king's
 * pass-over square, so e1g1 is illegal; the queenside path (e1/d1/c1)
 * is clean. (FEN corrected from the brief's 4k1r1, which puts the rook
 * on g8 and is an into-check case, not a through-check case.) */
static void test_castling_through_check(void)
{
    ZugPosition pos;

    load_fen("4kr2/8/8/8/8/8/8/R3K2R w KQkq - 0 1", &pos);
    TEST_ASSERT_FALSE(zug_move_is_legal(&pos, parse_pseudo(&pos, "e1g1")));
    TEST_ASSERT_TRUE(zug_move_is_legal(&pos, parse_pseudo(&pos, "e1c1")));
}

/* Castling into check: the black rook on g8 attacks g1, the king's
 * destination, so e1g1 is illegal. */
static void test_castling_into_check(void)
{
    ZugPosition pos;

    load_fen("4k1r1/8/8/8/8/8/8/R3K2R w KQkq - 0 1", &pos);
    TEST_ASSERT_FALSE(zug_move_is_legal(&pos, parse_pseudo(&pos, "e1g1")));
    TEST_ASSERT_TRUE(zug_move_is_legal(&pos, parse_pseudo(&pos, "e1c1")));
}

/* Castling out of check: the black rook on e2 checks the king on e1,
 * so both castles are illegal; only the three king escapes remain
 * (d2/f2 stay on the rank-2 ray, every rook move leaves the check). */
static void test_castling_out_of_check(void)
{
    ZugPosition pos;
    ZugMove moves[ZUG_MOVE_LIST_MAX];
    size_t count;

    load_fen("4k3/8/8/8/8/8/4r3/R3K2R w KQkq - 0 1", &pos);

    TEST_ASSERT_FALSE(zug_move_is_legal(&pos, parse_pseudo(&pos, "e1g1")));
    TEST_ASSERT_FALSE(zug_move_is_legal(&pos, parse_pseudo(&pos, "e1c1")));

    count = legal_list(&pos, moves);
    TEST_ASSERT_EQUAL_UINT64(3, (uint64_t)count);
    assert_move_present(moves, count, "e1d1");
    assert_move_present(moves, count, "e1f1");
    assert_move_present(moves, count, "e1e2");
}

static void test_castling_black(void)
{
    ZugPosition pos;
    ZugMove moves[ZUG_MOVE_LIST_MAX];
    size_t count;

    load_fen("r3k2r/8/8/8/8/8/8/R3K2R b KQkq - 0 1", &pos);
    TEST_ASSERT_TRUE(zug_move_is_legal(&pos, parse_pseudo(&pos, "e8g8")));
    TEST_ASSERT_TRUE(zug_move_is_legal(&pos, parse_pseudo(&pos, "e8c8")));

    /* Through check: the white rook on f1 attacks f8. */
    load_fen("r3k2r/8/8/8/8/8/5R2/4K3 b kq - 0 1", &pos);
    TEST_ASSERT_FALSE(zug_move_is_legal(&pos, parse_pseudo(&pos, "e8g8")));
    TEST_ASSERT_TRUE(zug_move_is_legal(&pos, parse_pseudo(&pos, "e8c8")));

    /* Into check: the white rook on g1 attacks g8. */
    load_fen("r3k2r/8/8/8/8/8/6R1/4K3 b kq - 0 1", &pos);
    TEST_ASSERT_FALSE(zug_move_is_legal(&pos, parse_pseudo(&pos, "e8g8")));
    TEST_ASSERT_TRUE(zug_move_is_legal(&pos, parse_pseudo(&pos, "e8c8")));

    /* Out of check: the white rook on e7 checks e8. */
    load_fen("r3k2r/4R3/8/8/8/8/8/4K3 b kq - 0 1", &pos);
    TEST_ASSERT_FALSE(zug_move_is_legal(&pos, parse_pseudo(&pos, "e8g8")));
    TEST_ASSERT_FALSE(zug_move_is_legal(&pos, parse_pseudo(&pos, "e8c8")));
    count = legal_list(&pos, moves);
    TEST_ASSERT_EQUAL_UINT64(3, (uint64_t)count);
    assert_move_present(moves, count, "e8d8");
    assert_move_present(moves, count, "e8e7");
    assert_move_present(moves, count, "e8f8");
}

/* ---- legal subset of pseudo-legal ---- */

static void test_legal_subset_of_pseudo_legal(void)
{
    for (size_t i = 0; i < COUNT_OF(AGREEMENT_FENS); ++i) {
        ZugPosition pos;
        ZugMove pseudo[ZUG_MOVE_LIST_MAX];
        ZugMove legal[ZUG_MOVE_LIST_MAX];
        size_t pseudo_count;
        size_t legal_count;

        load_fen(AGREEMENT_FENS[i], &pos);
        pseudo_count = gen_list(&pos, pseudo);
        legal_count = legal_list(&pos, legal);
        TEST_ASSERT_TRUE_MESSAGE(legal_count <= pseudo_count,
                                 AGREEMENT_FENS[i]);

        for (size_t j = 0; j < legal_count; ++j) {
            bool found = false;

            for (size_t k = 0; k < pseudo_count && !found; ++k) {
                found = zug_move_from(pseudo[k]) == zug_move_from(legal[j]) &&
                        zug_move_to(pseudo[k]) == zug_move_to(legal[j]) &&
                        zug_move_kind(pseudo[k]) == zug_move_kind(legal[j]) &&
                        zug_move_promotion(pseudo[k]) ==
                            zug_move_promotion(legal[j]);
            }
            TEST_ASSERT_TRUE_MESSAGE(found, "legal move not pseudo-legal");
        }
    }
}

/* ---- agreement with the canonical make/unmake king-safety probe ---- */

static void test_agreement_with_probe(void)
{
    for (size_t i = 0; i < COUNT_OF(AGREEMENT_FENS); ++i) {
        ZugPosition pos;
        ZugMove moves[ZUG_MOVE_LIST_MAX];
        size_t count;

        load_fen(AGREEMENT_FENS[i], &pos);
        count = gen_list(&pos, moves);

        for (size_t j = 0; j < count; ++j) {
            char name[ZUG_MOVE_NAME_SIZE];

            TEST_ASSERT_TRUE(zug_move_name(moves[j], name, sizeof(name)) >= 0);
            TEST_ASSERT_EQUAL_INT_MESSAGE(probe_is_legal(&pos, moves[j]),
                                          zug_move_is_legal(&pos, moves[j]),
                                          name);
        }
    }
}

/* ---- depth-1 legal counts (published perft(1)) ---- */

static void test_legal_count_oracles(void)
{
    static const struct {
        const char *fen;
        size_t expected;
    } oracles[] = {
        {START_FEN, 20},
        {KIWIPETE_FEN, 48},
        /* CPW Position 3: 16 pseudo-legal minus the two pinned-pawn
         * moves (b5b6, a5b6) = the published legal perft(1) of 14. */
        {CPW3_FEN, 14},
        {"rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8", 44},
        {"r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1", 6},
        {"r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - "
         "0 10",
         46},
        {"r3k2r/8/8/8/8/8/8/R3K2R w KQkq - 0 1", 26},
    };

    for (size_t i = 0; i < COUNT_OF(oracles); ++i) {
        ZugPosition pos;
        ZugMove moves[ZUG_MOVE_LIST_MAX];
        size_t count;

        load_fen(oracles[i].fen, &pos);
        count = legal_list(&pos, moves);
        TEST_ASSERT_EQUAL_UINT64_MESSAGE((uint64_t)oracles[i].expected,
                                         (uint64_t)count, oracles[i].fen);
    }
}

/* ---- make/unmake stability over the legal list ---- */

static void test_make_unmake_stability(void)
{
    static const char *const fens[] = {
        START_FEN,
        KIWIPETE_FEN,
        CPW3_FEN,
        "4k3/8/8/8/8/8/4r3/R3K2R w KQkq - 0 1",
        EP_DISCOVERED_CHECK_FEN,
        "r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1",
    };

    for (size_t i = 0; i < COUNT_OF(fens); ++i) {
        ZugPosition original;
        ZugPosition working;
        ZugMove moves[ZUG_MOVE_LIST_MAX];
        size_t count;

        load_fen(fens[i], &original);
        working = original;
        count = legal_list(&working, moves);

        for (size_t j = 0; j < count; ++j) {
            ZugUndo undo;

            zug_position_make(&working, moves[j], &undo);
            TEST_ASSERT_TRUE(zug_position_is_valid(&working));
            zug_position_unmake(&working, moves[j], &undo);
        }
        assert_positions_equal(&working, &original);
    }
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_square_attacked_rook_blocker);
    RUN_TEST(test_square_attacked_rook_clear_ray);
    RUN_TEST(test_square_attacked_rook_own_blocker);
    RUN_TEST(test_square_attacked_pawns);
    RUN_TEST(test_square_attacked_knight_king);
    RUN_TEST(test_cpw3_pinned_pawn);
    RUN_TEST(test_pinned_piece_in_check);
    RUN_TEST(test_pinned_piece_not_in_check);
    RUN_TEST(test_en_passant_discovered_check);
    RUN_TEST(test_castling_both_legal);
    RUN_TEST(test_castling_through_check);
    RUN_TEST(test_castling_into_check);
    RUN_TEST(test_castling_out_of_check);
    RUN_TEST(test_castling_black);
    RUN_TEST(test_legal_subset_of_pseudo_legal);
    RUN_TEST(test_agreement_with_probe);
    RUN_TEST(test_legal_count_oracles);
    RUN_TEST(test_make_unmake_stability);
    return UNITY_END();
}
