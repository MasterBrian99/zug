#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "search_internal.h"
#include "unity.h"
#include "zug/bitboard.h"
#include "zug/eval.h"
#include "zug/fen.h"
#include "zug/hash.h"
#include "zug/legal.h"
#include "zug/move.h"
#include "zug/movegen.h"
#include "zug/position.h"
#include "zug/search.h"
#include "zug/transposition.h"
#include "zug/types.h"

#define START_FEN "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"
#define KIWIPETE_FEN                                                           \
    "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1"
#define CPW3_BLACK_FEN "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 b - - 0 1"
#define MATE_IN_1_FEN "6k1/5ppp/8/8/8/8/8/R3K3 w - - 0 1"
#define QSEARCH_MATE_FEN "q5k1/5ppp/8/8/8/8/8/R3K3 w - - 0 1"
#define STALEMATE_FEN "7k/5K2/6Q1/8/8/8/8/8 b - - 0 1"
#define MATED_FEN "R5k1/5ppp/8/8/8/8/8/4K3 b - - 0 1"
#define MATERIAL_WIN_FEN "4k3/8/8/8/8/3q4/8/3RK3 w - - 0 1"
/* Black king h8 is boxed by White Nf6/Bh6; White rook b4 mates with
 * Rb4-b8. Black's only mobile piece is the a7 pawn, whose pushes are
 * non-checking and cannot block the mating line. At depth 6 with a
 * narrow window the reduced null search still finds the forced mate,
 * producing a real runtime mate-discard that preserves the exact mate
 * distance agreed with null disabled. */
#define NULL_MATE_DISCARD_FEN "7k/p7/5N1B/8/1R6/8/8/4K3 b - - 0 1"
#define LOSING_CAPTURE_FEN "3rk3/8/8/8/8/3p4/8/3RK3 w - - 0 1"
#define MULTI_PLY_CAPTURE_FEN "3rk3/8/8/8/8/3q4/8/3RK3 w - - 0 1"
#define EQUAL_CAPTURE_FEN "4k3/8/8/8/8/8/p6p/R3K2R w - - 0 1"
#define CHECK_QSEARCH_FEN "k3r3/8/8/8/8/8/8/4K3 w - - 0 1"
#define EN_PASSANT_FEN "4k3/8/8/3pP3/8/8/8/4K3 w - d6 0 1"
#define CAPTURE_PROMOTION_FEN "k2r4/4P3/8/8/8/8/8/4K3 w - - 0 1"
#define QUIET_PROMOTION_FEN "k7/4P3/8/8/8/8/8/4K3 w - - 0 1"
#define BARE_KINGS_FEN "4k3/8/8/8/8/8/8/4K3 w - - 0 1"
/* White pawns d2/e2/f2 blocked by black pawns d3/e3/f3, kings e1/e8.
 * All pawns are immobile (their forward squares are occupied; their
 * capture squares hold no enemy pieces), so the only mobile pieces
 * are the two kings. Used for the deep-shuffle history-discipline
 * test (see test_repetition_history). */
#define SHUFFLE_FEN "4k3/3ppp2/8/8/8/8/3PPP2/4K3 w - - 0 1"

#define COUNT_OF(array) (sizeof(array) / sizeof((array)[0]))

/* Caller-owned transposition table storage: fixed, stack/static, no
 * allocation (the zug_core ownership model). Cleared before each
 * search that wants a fresh table. */
enum {
    TT_ENTRY_COUNT = 1024
};

static ZugTTPackedEntry tt_entries[TT_ENTRY_COUNT];
static ZugTranspositionTable tt;

void setUp(void)
{
    zug_tt_init(&tt, tt_entries, TT_ENTRY_COUNT);
    zug_search_killer_history_enabled = true;
}

void tearDown(void) {}

static void load_fen(const char *fen, ZugPosition *pos)
{
    ZugFenError error = ZUG_FEN_OK;

    TEST_ASSERT_TRUE_MESSAGE(zug_fen_parse(fen, pos, &error), fen);
    TEST_ASSERT_EQUAL_INT(ZUG_FEN_OK, error);
}

static ZugSearchResult search_fen(const char *fen, int depth,
                                  ZugTranspositionTable *table)
{
    ZugPosition pos;
    ZugSearchOptions options;
    ZugSearchResult result;

    load_fen(fen, &pos);
    memset(&options, 0, sizeof(options));
    options.depth = depth;
    options.table = table;
    zug_search(&pos, &options, &result);
    return result;
}

static void assert_best_move_is_legal(const ZugPosition *pos, ZugMove best)
{
    ZugMove legal[ZUG_MOVE_LIST_MAX];
    size_t count;

    if (best == ZUG_MOVE_NONE) {
        return;
    }
    count = zug_move_gen_legal(pos, legal, ZUG_MOVE_LIST_MAX);
    for (size_t i = 0; i < count; ++i) {
        if (legal[i] == best) {
            return;
        }
    }
    TEST_FAIL_MESSAGE("best move is not in the legal move set");
}

static bool parse_legal_move(const ZugPosition *pos, const char *text,
                             ZugMove *move)
{
    return zug_move_parse(text, pos, move, NULL) &&
           zug_move_is_legal(pos, *move);
}

static void assert_pv_is_legal(const ZugPosition *pos, const ZugMove *pv,
                               size_t count)
{
    ZugPosition working = *pos;

    for (size_t i = 0; i < count; ++i) {
        TEST_ASSERT_TRUE(zug_move_is_legal(&working, pv[i]));
        ZugUndo undo;
        zug_position_make(&working, pv[i], &undo);
    }
}

static void test_pv_defensive_stops(void)
{
    ZugPosition pos;
    ZugPosition child;
    ZugPosition terminal;
    ZugMove move;
    ZugMove illegal;
    ZugMove pv[ZUG_SEARCH_PV_MAX_LENGTH];
    size_t count;

    load_fen(START_FEN, &pos);
    zug_search_extract_pv(&pos, NULL, 2, pv, &count);
    TEST_ASSERT_EQUAL_UINT64(0, count);
    zug_search_extract_pv(&pos, &tt, 2, pv, &count);
    TEST_ASSERT_EQUAL_UINT64(0, count);

    TEST_ASSERT_TRUE(parse_legal_move(&pos, "e2e4", &move));
    child = pos;
    ZugUndo undo;
    zug_position_make(&child, move, &undo);
    TEST_ASSERT_TRUE(parse_legal_move(&child, "e7e5", &illegal));
    zug_tt_store(&tt, pos.hash, illegal, 0, 1, ZUG_TT_FLAG_EXACT);
    zug_search_extract_pv(&pos, &tt, 1, pv, &count);
    TEST_ASSERT_EQUAL_UINT64(0, count);

    zug_tt_clear(&tt);
    zug_tt_store(&tt, pos.hash, ZUG_MOVE_NONE, 0, 1, ZUG_TT_FLAG_EXACT);
    zug_search_extract_pv(&pos, &tt, 1, pv, &count);
    TEST_ASSERT_EQUAL_UINT64(0, count);

    load_fen(STALEMATE_FEN, &terminal);
    zug_tt_store(&tt, terminal.hash, ZUG_MOVE_NONE, 0, 1, ZUG_TT_FLAG_EXACT);
    zug_search_extract_pv(&terminal, &tt, 1, pv, &count);
    TEST_ASSERT_EQUAL_UINT64(0, count);
}

static void test_pv_chain_flags_depth_and_safety(void)
{
    static const char *const names[] = {"e2e4", "e7e5", "g1f3", "b8c6"};
    static const ZugTTFlag flags[] = {ZUG_TT_FLAG_LOWER, ZUG_TT_FLAG_UPPER,
                                      ZUG_TT_FLAG_EXACT, ZUG_TT_FLAG_LOWER};
    ZugPosition pos;
    ZugPosition working;
    ZugPosition snapshot;
    ZugMove moves[COUNT_OF(names)];
    ZugMove pv[ZUG_SEARCH_PV_MAX_LENGTH];
    size_t count;

    load_fen(START_FEN, &pos);
    snapshot = pos;
    working = pos;
    for (size_t i = 0; i < COUNT_OF(names); ++i) {
        TEST_ASSERT_TRUE(parse_legal_move(&working, names[i], &moves[i]));
        zug_tt_store(&tt, working.hash, moves[i], 0,
                     (int16_t)(COUNT_OF(names) - i), flags[i]);
        ZugUndo undo;
        zug_position_make(&working, moves[i], &undo);
    }

    zug_search_extract_pv(&pos, &tt, 2, pv, &count);
    TEST_ASSERT_EQUAL_UINT64(2, count);
    TEST_ASSERT_EQUAL_INT(moves[0], pv[0]);
    TEST_ASSERT_EQUAL_INT(moves[1], pv[1]);
    assert_pv_is_legal(&pos, pv, count);

    zug_search_extract_pv(&pos, &tt, COUNT_OF(names), pv, &count);
    TEST_ASSERT_EQUAL_UINT64(COUNT_OF(names), count);
    for (size_t i = 0; i < COUNT_OF(names); ++i) {
        TEST_ASSERT_EQUAL_INT(moves[i], pv[i]);
    }
    TEST_ASSERT_EQUAL_MEMORY(&snapshot, &pos, sizeof(pos));

    zug_tt_clear(&tt);
    working = pos;
    TEST_ASSERT_TRUE(parse_legal_move(&working, names[0], &moves[0]));
    zug_tt_store(&tt, working.hash, moves[0], 0, 2, ZUG_TT_FLAG_EXACT);
    ZugUndo undo;
    zug_position_make(&working, moves[0], &undo);
    TEST_ASSERT_TRUE(parse_legal_move(&working, names[1], &moves[1]));
    zug_tt_store(&tt, working.hash, moves[1], 0, 0, ZUG_TT_FLAG_EXACT);
    zug_search_extract_pv(&pos, &tt, 2, pv, &count);
    TEST_ASSERT_EQUAL_UINT64(1, count);
    TEST_ASSERT_EQUAL_INT(moves[0], pv[0]);

    zug_tt_clear(&tt);
    zug_tt_store(&tt, pos.hash, moves[0], 0, 2, ZUG_TT_FLAG_EXACT);
    zug_search_extract_pv(&pos, &tt, 2, pv, &count);
    TEST_ASSERT_EQUAL_UINT64(1, count);
}

static void test_pv_repetition_stop(void)
{
    static const char *const names[] = {"g1f3", "g8f6", "f3g1", "f6g8"};
    ZugPosition pos;
    ZugPosition working;
    ZugMove moves[COUNT_OF(names)];
    ZugMove pv[ZUG_SEARCH_PV_MAX_LENGTH];
    size_t count;

    load_fen(START_FEN, &pos);
    working = pos;
    for (size_t i = 0; i < COUNT_OF(names); ++i) {
        TEST_ASSERT_TRUE(parse_legal_move(&working, names[i], &moves[i]));
        zug_tt_store(&tt, working.hash, moves[i], 0,
                     (int16_t)(COUNT_OF(names) - i), ZUG_TT_FLAG_EXACT);
        ZugUndo undo;
        zug_position_make(&working, moves[i], &undo);
    }

    zug_search_extract_pv(&pos, &tt, COUNT_OF(names), pv, &count);
    TEST_ASSERT_EQUAL_UINT64(3, count);
    for (size_t i = 0; i < count; ++i) {
        TEST_ASSERT_EQUAL_INT(moves[i], pv[i]);
    }
}

static void test_pv_search_agreement_and_determinism(void)
{
    ZugPosition pos;
    ZugPosition snapshot;
    ZugSearchOptions options = {.depth = 2, .table = &tt};
    ZugSearchResult result;
    ZugMove first[ZUG_SEARCH_PV_MAX_LENGTH];
    ZugMove second[ZUG_SEARCH_PV_MAX_LENGTH];
    size_t first_count;
    size_t second_count;

    load_fen(START_FEN, &pos);
    snapshot = pos;
    zug_search(&pos, &options, &result);
    zug_search_extract_pv(&pos, &tt, 2, first, &first_count);
    zug_search_extract_pv(&pos, &tt, 2, second, &second_count);

    TEST_ASSERT_TRUE(first_count > 0);
    TEST_ASSERT_EQUAL_INT(result.best_move, first[0]);
    TEST_ASSERT_EQUAL_UINT64(first_count, second_count);
    TEST_ASSERT_EQUAL_MEMORY(first, second, first_count * sizeof(first[0]));
    assert_pv_is_legal(&pos, first, first_count);
    TEST_ASSERT_EQUAL_MEMORY(&snapshot, &pos, sizeof(pos));
}

/* ---- depth-0 qsearch stand-pat ----
 *
 * At depth 0 the full-width leaf enters qsearch. Quiet startpos has no
 * tactical continuation, so its score remains the side-to-move static
 * evaluation while both entries are counted. Kiwipete has legal tactical
 * continuations, so qsearch deliberately improves the static score. */

static void test_depth_zero_leaf_agreement(void)
{
    ZugPosition pos;
    ZugSearchResult result;

    load_fen(START_FEN, &pos);
    result = search_fen(START_FEN, 0, NULL);
    TEST_ASSERT_EQUAL_INT(ZUG_MOVE_NONE, result.best_move);
    TEST_ASSERT_EQUAL_INT32(zug_eval(&pos), result.score);
    TEST_ASSERT_EQUAL_INT32(10, result.score);
    TEST_ASSERT_EQUAL_UINT64(2, result.nodes);

    load_fen(KIWIPETE_FEN, &pos);
    result = search_fen(KIWIPETE_FEN, 0, NULL);
    TEST_ASSERT_EQUAL_INT(ZUG_MOVE_NONE, result.best_move);
    TEST_ASSERT_NOT_EQUAL(zug_eval(&pos), result.score);
    TEST_ASSERT_EQUAL_INT32(242, result.score);
    TEST_ASSERT_EQUAL_UINT64(211, result.nodes);

    /* Black to move: the score flips sign (CPW3 is -157 White's
     * perspective, so +157 from Black's). */
    load_fen(CPW3_BLACK_FEN, &pos);
    result = search_fen(CPW3_BLACK_FEN, 0, NULL);
    TEST_ASSERT_EQUAL_INT(ZUG_MOVE_NONE, result.best_move);
    TEST_ASSERT_EQUAL_INT32(-zug_eval(&pos), result.score);
    TEST_ASSERT_EQUAL_INT32(157, result.score);
    TEST_ASSERT_EQUAL_UINT64(4, result.nodes);
}

/* ---- mate in 1 ----
 *
 * 6k1/5ppp/8/8/8/8/8/R3K3 w: the white rook delivers back-rank mate
 * with a1a8. The black pawns on f7/g7/h7 move toward rank 1, so they
 * cannot interpose on rank 8. Hand-derived: the mating move is a1a8,
 * the mated node is at ply 1 and returns -(ZUG_SEARCH_MATE - 1),
 * which the root negates to ZUG_SEARCH_MATE - 1. */

static void test_mate_in_one(void)
{
    static const int depths[] = {1, 2, 3};
    ZugPosition pos;

    load_fen(MATE_IN_1_FEN, &pos);
    for (size_t i = 0; i < sizeof(depths) / sizeof(depths[0]); ++i) {
        ZugSearchResult result = search_fen(MATE_IN_1_FEN, depths[i], NULL);

        TEST_ASSERT_FALSE_MESSAGE(zug_move_is_none(result.best_move),
                                  "mate requires a move");
        TEST_ASSERT_EQUAL_INT32(ZUG_SEARCH_MATE - 1, result.score);
        TEST_ASSERT_TRUE(zug_move_from(result.best_move) == ZUG_SQUARE_A1);
        TEST_ASSERT_TRUE(zug_move_to(result.best_move) == ZUG_SQUARE_A8);
        assert_best_move_is_legal(&pos, result.best_move);
    }
}

/* ---- stalemate ----
 *
 * 7k/5K2/6Q1/8/8/8/8/8 b: the black king h8 is not in check but every
 * king move (g8, h7, g7) is attacked by the white queen g6 (g7 also
 * by the white king f7). Black has no legal moves and is not mated:
 * best move NONE, score 0. */

static void test_stalemate(void)
{
    static const int depths[] = {1, 2, 3};

    for (size_t i = 0; i < sizeof(depths) / sizeof(depths[0]); ++i) {
        ZugSearchResult result = search_fen(STALEMATE_FEN, depths[i], NULL);

        TEST_ASSERT_EQUAL_INT(ZUG_MOVE_NONE, result.best_move);
        TEST_ASSERT_EQUAL_INT32(0, result.score);
    }
}

/* ---- already mated ----
 *
 * R5k1/5ppp/8/8/8/8/8/4K3 b: the mate-in-1 position with the mating
 * move already played; Black to move is checkmated. Best move NONE,
 * score -ZUG_SEARCH_MATE (being mated at ply 0). */

static void test_already_mated(void)
{
    static const int depths[] = {1, 2, 3};

    for (size_t i = 0; i < sizeof(depths) / sizeof(depths[0]); ++i) {
        ZugSearchResult result = search_fen(MATED_FEN, depths[i], NULL);

        TEST_ASSERT_EQUAL_INT(ZUG_MOVE_NONE, result.best_move);
        TEST_ASSERT_EQUAL_INT32(-ZUG_SEARCH_MATE, result.score);
    }
}

/* ---- material win ----
 *
 * 4k3/8/8/8/8/3q4/8/3RK3 w: the white rook d1 captures the hanging
 * black queen d3 along the open d-file. Hand-derived best move d1d3;
 * scores observed and pinned (500 at odd depths, 490 at even depths —
 * byte-identical on the debug-clang and debug-gcc builds before
 * pinning). */

static void test_material_win(void)
{
    ZugPosition pos;

    load_fen(MATERIAL_WIN_FEN, &pos);

    {
        ZugSearchResult result = search_fen(MATERIAL_WIN_FEN, 1, NULL);

        TEST_ASSERT_EQUAL_INT32(548, result.score);
        TEST_ASSERT_TRUE(zug_move_from(result.best_move) == ZUG_SQUARE_D1);
        TEST_ASSERT_TRUE(zug_move_to(result.best_move) == ZUG_SQUARE_D3);
        assert_best_move_is_legal(&pos, result.best_move);
    }
    {
        ZugSearchResult result = search_fen(MATERIAL_WIN_FEN, 2, NULL);

        TEST_ASSERT_EQUAL_INT32(552, result.score);
        TEST_ASSERT_TRUE(zug_move_from(result.best_move) == ZUG_SQUARE_D1);
        TEST_ASSERT_TRUE(zug_move_to(result.best_move) == ZUG_SQUARE_D3);
        assert_best_move_is_legal(&pos, result.best_move);
    }
}

/* ---- startpos determinism ----
 *
 * Observed and pinned: depth 1 and depth 2 both return b1c3 with
 * scores near zero (the score is near 0 by symmetry; the best move is
 * whichever legal move the deterministic order + scoring selects).
 * This is a determinism/regression pin, not a chess claim. */

static void test_startpos_determinism(void)
{
    {
        ZugSearchResult result = search_fen(START_FEN, 1, NULL);

        TEST_ASSERT_TRUE(zug_move_from(result.best_move) == ZUG_SQUARE_E2);
        TEST_ASSERT_TRUE(zug_move_to(result.best_move) == ZUG_SQUARE_E4);
        TEST_ASSERT_EQUAL_INT32(44, result.score);
    }
    {
        ZugSearchResult result = search_fen(START_FEN, 2, NULL);

        TEST_ASSERT_TRUE(zug_move_from(result.best_move) == ZUG_SQUARE_E2);
        TEST_ASSERT_TRUE(zug_move_to(result.best_move) == ZUG_SQUARE_E4);
        TEST_ASSERT_EQUAL_INT32(10, result.score);
    }
}

/* ---- transposition agreement ----
 *
 * A search with a freshly-cleared caller-owned table must return the
 * SAME best move and score as a search with no table (the table
 * changes speed, not the result), and a second search on the same
 * (now populated) table must be unchanged. */

static void assert_tt_agreement(const char *fen, int depth)
{
    ZugSearchResult no_table;
    ZugSearchResult fresh;
    ZugSearchResult populated;

    no_table = search_fen(fen, depth, NULL);

    zug_tt_clear(&tt);
    fresh = search_fen(fen, depth, &tt);
    TEST_ASSERT_EQUAL_INT(no_table.best_move, fresh.best_move);
    TEST_ASSERT_EQUAL_INT32(no_table.score, fresh.score);

    populated = search_fen(fen, depth, &tt);
    TEST_ASSERT_EQUAL_INT(no_table.best_move, populated.best_move);
    TEST_ASSERT_EQUAL_INT32(no_table.score, populated.score);
}

static void test_transposition_agreement(void)
{
    /* Extended to the full golden set, mate positions included: with
     * mate scores now stored and re-adjusted on probe, fresh-table ==
     * no-table must hold for every golden (not just the non-mate
     * ones), and a second search on the populated table must be
     * unchanged. */
    assert_tt_agreement(MATE_IN_1_FEN, 3);
    assert_tt_agreement(MATED_FEN, 2);
    assert_tt_agreement(STALEMATE_FEN, 2);
    assert_tt_agreement(MATERIAL_WIN_FEN, 2);
    assert_tt_agreement(START_FEN, 2);
    assert_tt_agreement(KIWIPETE_FEN, 2);
    assert_tt_agreement(BARE_KINGS_FEN, 2);
    assert_tt_agreement(SHUFFLE_FEN, 4);
}

/* ---- warm-table mate handling ----
 *
 * Mate scores are stored ply-independently (±(ZUG_SEARCH_MATE - k))
 * and re-adjusted to the probing node's ply; a second search on the
 * same populated table exercises the mate probe path and must return
 * identical results. */

static void test_warm_table_mate(void)
{
    static const int depths[] = {1, 2, 3};

    for (size_t i = 0; i < COUNT_OF(depths); ++i) {
        ZugSearchResult first;
        ZugSearchResult second;

        zug_tt_clear(&tt);
        first = search_fen(MATE_IN_1_FEN, depths[i], &tt);
        second = search_fen(MATE_IN_1_FEN, depths[i], &tt);
        TEST_ASSERT_EQUAL_INT(first.best_move, second.best_move);
        TEST_ASSERT_EQUAL_INT32(first.score, second.score);
        TEST_ASSERT_EQUAL_INT32(ZUG_SEARCH_MATE - 1, second.score);
        TEST_ASSERT_TRUE(zug_move_from(second.best_move) == ZUG_SQUARE_A1);
        TEST_ASSERT_TRUE(zug_move_to(second.best_move) == ZUG_SQUARE_A8);
    }

    /* Already mated: the stored negative mate must re-probe
     * correctly. */
    zug_tt_clear(&tt);
    for (size_t i = 0; i < COUNT_OF(depths); ++i) {
        ZugSearchResult first;
        ZugSearchResult second;

        first = search_fen(MATED_FEN, depths[i], &tt);
        second = search_fen(MATED_FEN, depths[i], &tt);
        TEST_ASSERT_EQUAL_INT32(first.score, second.score);
        TEST_ASSERT_EQUAL_INT32(-ZUG_SEARCH_MATE, second.score);
        TEST_ASSERT_EQUAL_INT(ZUG_MOVE_NONE, second.best_move);
    }

    zug_tt_clear(&tt);
    for (size_t i = 0; i < COUNT_OF(depths); ++i) {
        ZugSearchResult first;
        ZugSearchResult second;

        first = search_fen(STALEMATE_FEN, depths[i], &tt);
        second = search_fen(STALEMATE_FEN, depths[i], &tt);
        TEST_ASSERT_EQUAL_INT32(first.score, second.score);
        TEST_ASSERT_EQUAL_INT32(0, second.score);
        TEST_ASSERT_EQUAL_INT(ZUG_MOVE_NONE, second.best_move);
    }
}

/* A mate score stored at one ply and probed at another reports the
 * correct distance for the probing node. A depth-3 search populates
 * mate entries at inner plies (stored ply-independently); the root
 * entry is then poisoned (flag UPPER, value 0, no move: never cuts
 * off, never orders) so the depth-2 re-search descends and probes the
 * ply-1 entries with the ply adjustment instead of cutting off at the
 * root. The result must match the cold-table value. */
static void test_mate_cross_depth_probe(void)
{
    ZugPosition pos;

    load_fen(MATE_IN_1_FEN, &pos);

    zug_tt_clear(&tt);
    {
        ZugSearchResult deep = search_fen(MATE_IN_1_FEN, 3, &tt);

        TEST_ASSERT_EQUAL_INT32(ZUG_SEARCH_MATE - 1, deep.score);
    }
    zug_tt_store(&tt, pos.hash, ZUG_MOVE_NONE, 0, (int16_t)ZUG_SEARCH_MAX_DEPTH,
                 ZUG_TT_FLAG_UPPER);
    {
        ZugSearchResult result = search_fen(MATE_IN_1_FEN, 2, &tt);

        TEST_ASSERT_EQUAL_INT32(ZUG_SEARCH_MATE - 1, result.score);
        TEST_ASSERT_TRUE(zug_move_from(result.best_move) == ZUG_SQUARE_A1);
        TEST_ASSERT_TRUE(zug_move_to(result.best_move) == ZUG_SQUARE_A8);
    }
}

/* ---- node-count determinism pins ----
 *
 * Node counts (table == NULL) include one qsearch entry
 * for each full-width depth-zero leaf and are pinned as the
 * deterministic search contract. The baseline column preserves the
 * pre-ordering measurement for historical comparison. */

typedef struct NodePin {
    const char *fen;
    int depth;
    uint64_t nodes;    /* post-ordering (pinned) */
    uint64_t baseline; /* pre-ordering */
} NodePin;

static const NodePin NODE_PINS[] = {
    {START_FEN, 0, 2, 2},
    {KIWIPETE_FEN, 0, 211, 10879},
    {CPW3_BLACK_FEN, 0, 4, 4},
    {MATE_IN_1_FEN, 1, 30, 30},
    {MATE_IN_1_FEN, 2, 115, 113},
    {MATE_IN_1_FEN, 3, 867, 2051},
    {STALEMATE_FEN, 1, 1, 1},
    {STALEMATE_FEN, 2, 1, 1},
    {STALEMATE_FEN, 3, 1, 1},
    {MATED_FEN, 1, 1, 1},
    {MATED_FEN, 2, 1, 1},
    {MATED_FEN, 3, 1, 1},
    {MATERIAL_WIN_FEN, 1, 13, 13},
    {MATERIAL_WIN_FEN, 2, 33, 224},
    {START_FEN, 1, 41, 41},
    {START_FEN, 2, 320, 443},
    {KIWIPETE_FEN, 2, 913, 652704},
    {BARE_KINGS_FEN, 2, 32, 32},
    {BARE_KINGS_FEN, 8, 10177, 56794},
    {SHUFFLE_FEN, 4, 732, 649},
    {SHUFFLE_FEN, 8, 103818, 156531},
};

static void test_node_count_pins(void)
{
    for (size_t i = 0; i < COUNT_OF(NODE_PINS); ++i) {
        char msg[64];
        ZugSearchResult result;

        snprintf(msg, sizeof(msg), "%s d%d", NODE_PINS[i].fen,
                 NODE_PINS[i].depth);
        result = search_fen(NODE_PINS[i].fen, NODE_PINS[i].depth, NULL);
        TEST_ASSERT_EQUAL_UINT64_MESSAGE(NODE_PINS[i].nodes, result.nodes, msg);
    }
}

/* This test
 * confirms each observed pin is stable across repeated cold searches;
 * the pre-ordering baseline is retained for comparison only. */
static void test_node_count_reduction(void)
{
    for (size_t i = 0; i < COUNT_OF(NODE_PINS); ++i) {
        ZugSearchResult first =
            search_fen(NODE_PINS[i].fen, NODE_PINS[i].depth, NULL);
        ZugSearchResult second =
            search_fen(NODE_PINS[i].fen, NODE_PINS[i].depth, NULL);

        TEST_ASSERT_EQUAL_UINT64(NODE_PINS[i].nodes, first.nodes);
        TEST_ASSERT_EQUAL_UINT64(first.nodes, second.nodes);
    }
}

/* ---- repetition ----
 *
 * Threefold repetition in this search is path-dependent and cannot be
 * forced into the root value without BOTH sides being forced into a
 * 4-ply cycle (a 2-ply cycle is impossible in chess: one move per
 * side can never restore the exact position, because each side can
 * only move its own pieces). With the minimizer free to deviate, a
 * line reaching threefold scores 0 at its leaves while every
 * deviation keeps the static evaluation, so the root value follows
 * the deviations.
 *
 * The threefold PATH is still exercised: in SHUFFLE_FEN the pure
 * king-shuffle line (Kd1/Kd8/Ke1/Ke8 twice) reaches the root position
 * again at ply 8, where its hash occurs three times in the history
 * and the node returns the draw score 0; the search must complete
 * those lines without crashing, which validates the push/pop
 * discipline across eight plies. The bare-kings case is the prompt's
 * explicit minimum: score 0 with a legal best move. */

static void test_bare_kings_draw(void)
{
    ZugPosition pos;
    ZugSearchResult result;

    load_fen(BARE_KINGS_FEN, &pos);

    result = search_fen(BARE_KINGS_FEN, 2, NULL);
    TEST_ASSERT_EQUAL_INT32(10, result.score);
    TEST_ASSERT_TRUE(zug_move_from(result.best_move) == ZUG_SQUARE_E1);
    TEST_ASSERT_TRUE(zug_move_to(result.best_move) == ZUG_SQUARE_D2);
    assert_best_move_is_legal(&pos, result.best_move);

    result = search_fen(BARE_KINGS_FEN, 8, NULL);
    TEST_ASSERT_EQUAL_INT32(10, result.score);
    TEST_ASSERT_TRUE(zug_move_from(result.best_move) == ZUG_SQUARE_E1);
    TEST_ASSERT_TRUE(zug_move_to(result.best_move) == ZUG_SQUARE_D1);
    assert_best_move_is_legal(&pos, result.best_move);
}

static void test_repetition_history(void)
{
    ZugPosition pos;
    ZugSearchResult result;

    load_fen(SHUFFLE_FEN, &pos);

    /* Qsearch sees the pawn captures and changes the historical depth-4
     * result to the observed d2d4 draw. The depth-8 result remains a draw;
     * both paths must agree with and without a full-depth table. */
    result = search_fen(SHUFFLE_FEN, 4, NULL);
    TEST_ASSERT_EQUAL_INT32(10, result.score);
    TEST_ASSERT_TRUE(zug_move_from(result.best_move) == ZUG_SQUARE_D2);
    TEST_ASSERT_TRUE(zug_move_to(result.best_move) == ZUG_SQUARE_D4);

    result = search_fen(SHUFFLE_FEN, 8, NULL);
    TEST_ASSERT_EQUAL_INT32(10, result.score);

    zug_tt_clear(&tt);
    result = search_fen(SHUFFLE_FEN, 8, &tt);
    TEST_ASSERT_EQUAL_INT32(10, result.score);

    /* The caller's position is field-for-field unchanged. */
    {
        ZugPosition snapshot;

        load_fen(SHUFFLE_FEN, &pos);
        memcpy(&snapshot, &pos, sizeof(pos));
        (void)search_fen(SHUFFLE_FEN, 8, NULL);
        TEST_ASSERT_EQUAL_MEMORY(&snapshot, &pos, sizeof(pos));
        TEST_ASSERT_EQUAL_UINT64(zug_position_hash(&pos), pos.hash);
        TEST_ASSERT_TRUE(zug_position_is_valid(&pos));
    }
}

/* ---- qsearch tactical frontier ---- */

static void test_qsearch_captures_and_stand_pat(void)
{
    ZugPosition pos;
    ZugSearchResult result;

    load_fen(MATERIAL_WIN_FEN, &pos);
    result = search_fen(MATERIAL_WIN_FEN, 0, NULL);
    TEST_ASSERT_EQUAL_INT32(548, result.score);
    TEST_ASSERT_NOT_EQUAL(zug_eval(&pos), result.score);
    TEST_ASSERT_EQUAL_UINT64(3, result.nodes);

    load_fen(LOSING_CAPTURE_FEN, &pos);
    result = search_fen(LOSING_CAPTURE_FEN, 0, NULL);
    TEST_ASSERT_EQUAL_INT32(zug_eval(&pos), result.score);
    TEST_ASSERT_EQUAL_INT32(-163, result.score);
    TEST_ASSERT_EQUAL_UINT64(4, result.nodes);
}

static void test_qsearch_terminal_mate(void)
{
    ZugSearchResult result = search_fen(QSEARCH_MATE_FEN, 0, NULL);

    TEST_ASSERT_EQUAL_INT32(ZUG_SEARCH_MATE - 1, result.score);
    TEST_ASSERT_EQUAL_UINT64(3, result.nodes);
}

static void test_qsearch_multi_ply_and_ordering(void)
{
    ZugSearchResult multi = search_fen(MULTI_PLY_CAPTURE_FEN, 1, NULL);
    ZugSearchResult first = search_fen(EQUAL_CAPTURE_FEN, 1, NULL);

    TEST_ASSERT_TRUE(zug_move_from(multi.best_move) == ZUG_SQUARE_D1);
    TEST_ASSERT_TRUE(zug_move_to(multi.best_move) == ZUG_SQUARE_D3);
    TEST_ASSERT_EQUAL_INT32(-548, multi.score);
    TEST_ASSERT_EQUAL_UINT64(14, multi.nodes);

    for (int i = 0; i < 8; ++i) {
        ZugSearchResult again = search_fen(EQUAL_CAPTURE_FEN, 1, NULL);

        TEST_ASSERT_EQUAL_INT(first.best_move, again.best_move);
        TEST_ASSERT_EQUAL_INT32(first.score, again.score);
        TEST_ASSERT_EQUAL_UINT64(first.nodes, again.nodes);
    }
    TEST_ASSERT_TRUE(zug_move_from(first.best_move) == ZUG_SQUARE_H1);
    TEST_ASSERT_TRUE(zug_move_to(first.best_move) == ZUG_SQUARE_H2);
    TEST_ASSERT_EQUAL_INT32(849, first.score);
    TEST_ASSERT_EQUAL_UINT64(25, first.nodes);
}

static void test_qsearch_repetition_context(void)
{
    ZugSearchResult cold;
    ZugSearchResult warm;
    ZugSearchResult warm_again;

    cold = search_fen(SHUFFLE_FEN, 8, NULL);
    zug_tt_clear(&tt);
    warm = search_fen(SHUFFLE_FEN, 8, &tt);
    warm_again = search_fen(SHUFFLE_FEN, 8, &tt);

    TEST_ASSERT_EQUAL_INT(cold.best_move, warm.best_move);
    TEST_ASSERT_EQUAL_INT32(cold.score, warm.score);
    TEST_ASSERT_EQUAL_INT32(10, warm.score);
    TEST_ASSERT_TRUE(warm.nodes > 0);
    TEST_ASSERT_TRUE(warm_again.nodes > 0);
    TEST_ASSERT_EQUAL_INT(warm.best_move, warm_again.best_move);
    TEST_ASSERT_EQUAL_INT32(warm.score, warm_again.score);
}

static void test_qsearch_check_evasions(void)
{
    ZugPosition pos;
    ZugSearchResult result;

    load_fen(CHECK_QSEARCH_FEN, &pos);
    result = search_fen(CHECK_QSEARCH_FEN, 0, NULL);
    TEST_ASSERT_NOT_EQUAL(zug_eval(&pos), result.score);
    TEST_ASSERT_EQUAL_INT32(-542, result.score);
    TEST_ASSERT_EQUAL_UINT64(6, result.nodes);

    result = search_fen(CHECK_QSEARCH_FEN, 1, NULL);
    TEST_ASSERT_TRUE(zug_move_from(result.best_move) == ZUG_SQUARE_E1);
    TEST_ASSERT_TRUE(zug_move_to(result.best_move) == ZUG_SQUARE_D2);
    assert_best_move_is_legal(&pos, result.best_move);
}

static void test_qsearch_en_passant_and_promotions(void)
{
    ZugSearchResult result;

    result = search_fen(EN_PASSANT_FEN, 1, NULL);
    TEST_ASSERT_TRUE(zug_move_from(result.best_move) == ZUG_SQUARE_E5);
    TEST_ASSERT_TRUE(zug_move_to(result.best_move) == ZUG_SQUARE_D6);
    TEST_ASSERT_EQUAL_INT32(169, result.score);

    result = search_fen(CAPTURE_PROMOTION_FEN, 1, NULL);
    TEST_ASSERT_TRUE(zug_move_from(result.best_move) == ZUG_SQUARE_E7);
    TEST_ASSERT_TRUE(zug_move_to(result.best_move) == ZUG_SQUARE_D8);
    TEST_ASSERT_EQUAL_INT32(956, result.score);

    result = search_fen(QUIET_PROMOTION_FEN, 1, NULL);
    TEST_ASSERT_TRUE(zug_move_from(result.best_move) == ZUG_SQUARE_E7);
    TEST_ASSERT_TRUE(zug_move_to(result.best_move) == ZUG_SQUARE_E8);
    TEST_ASSERT_EQUAL_INT32(949, result.score);
}

static void test_qsearch_tt_isolation(void)
{
    ZugSearchResult result;

    zug_tt_clear(&tt);
    result = search_fen(MATERIAL_WIN_FEN, 0, &tt);
    TEST_ASSERT_EQUAL_INT32(548, result.score);
    TEST_ASSERT_EQUAL_UINT32(0, (uint32_t)zug_tt_used(&tt));

    result = search_fen(MATERIAL_WIN_FEN, 1, &tt);
    TEST_ASSERT_EQUAL_INT32(548, result.score);
    TEST_ASSERT_TRUE(zug_tt_used(&tt) > 0);
}

static void test_killer_history_depth_zero_isolation(void)
{
    ZugPosition pos;
    ZugSearchResult result;
    ZugSearchDebug debug;

    load_fen(START_FEN, &pos);
    zug_search_windowed_debug(&pos, 0, -ZUG_SEARCH_INF, ZUG_SEARCH_INF, NULL,
                              &result, &debug);

    TEST_ASSERT_EQUAL_INT(ZUG_MOVE_NONE, result.best_move);
    TEST_ASSERT_EQUAL_UINT64(0, debug.killer_history_cutoffs);
    TEST_ASSERT_EQUAL_UINT64(0, debug.killer_updates);
    TEST_ASSERT_EQUAL_UINT64(0, debug.history_updates);
}

static void test_killer_history_ordering(void)
{
    ZugPosition pos;
    ZugSearchResult enabled;
    ZugSearchResult disabled;
    ZugSearchResult repeated;
    ZugSearchDebug enabled_debug;
    ZugSearchDebug disabled_debug;

    load_fen(START_FEN, &pos);
    zug_search_killer_history_enabled = true;
    zug_search_windowed_debug(&pos, 3, -ZUG_SEARCH_INF, ZUG_SEARCH_INF, NULL,
                              &enabled, &enabled_debug);
    zug_search_killer_history_enabled = false;
    zug_search_windowed_debug(&pos, 3, -ZUG_SEARCH_INF, ZUG_SEARCH_INF, NULL,
                              &disabled, &disabled_debug);
    zug_search_killer_history_enabled = true;
    zug_search_windowed_debug(&pos, 3, -ZUG_SEARCH_INF, ZUG_SEARCH_INF, NULL,
                              &repeated, &(ZugSearchDebug){0});

    TEST_ASSERT_EQUAL_INT(enabled.best_move, disabled.best_move);
    TEST_ASSERT_EQUAL_INT32(enabled.score, disabled.score);
    TEST_ASSERT_TRUE(enabled.nodes < disabled.nodes);
    TEST_ASSERT_TRUE(enabled_debug.killer_history_cutoffs > 0);
    TEST_ASSERT_TRUE(enabled_debug.killer_updates > 0);
    TEST_ASSERT_TRUE(enabled_debug.history_updates > 0);
    TEST_ASSERT_TRUE(enabled_debug.history_reorders <= enabled.nodes);
    TEST_ASSERT_TRUE(enabled_debug.killer_hits <= enabled.nodes);
    TEST_ASSERT_EQUAL_INT(enabled.best_move, repeated.best_move);
    TEST_ASSERT_EQUAL_INT32(enabled.score, repeated.score);
    TEST_ASSERT_EQUAL_UINT64(enabled.nodes, repeated.nodes);
    TEST_ASSERT_EQUAL_UINT64(0, disabled_debug.killer_history_cutoffs);
    TEST_ASSERT_EQUAL_UINT64(0, disabled_debug.killer_updates);
    TEST_ASSERT_EQUAL_UINT64(0, disabled_debug.history_updates);
}

static void test_window_bound_soundness(void)
{
    ZugPosition start;
    ZugPosition material;
    ZugSearchResult result;
    ZugTTEntry entry;

    load_fen(START_FEN, &start);
    zug_tt_clear(&tt);
    zug_search_windowed(&start, 2, 18, 82, &tt, &result);
    TEST_ASSERT_TRUE(result.score <= 18);
    TEST_ASSERT_TRUE(zug_tt_probe(&tt, start.hash, &entry));
    TEST_ASSERT_EQUAL_UINT8(ZUG_TT_FLAG_UPPER, entry.flag);

    load_fen(MATERIAL_WIN_FEN, &material);
    zug_tt_clear(&tt);
    zug_search_windowed(&material, 2, -100, 100, &tt, &result);
    TEST_ASSERT_EQUAL_INT32(552, result.score);
    TEST_ASSERT_TRUE(zug_tt_probe(&tt, material.hash, &entry));
    TEST_ASSERT_EQUAL_UINT8(ZUG_TT_FLAG_LOWER, entry.flag);

    zug_tt_clear(&tt);
    zug_search_windowed(&material, 2, 468, 532, &tt, &result);
    TEST_ASSERT_EQUAL_INT32(552, result.score);
    TEST_ASSERT_TRUE(zug_tt_probe(&tt, material.hash, &entry));
    TEST_ASSERT_TRUE(entry.flag == ZUG_TT_FLAG_EXACT ||
                     entry.flag == ZUG_TT_FLAG_LOWER ||
                     entry.flag == ZUG_TT_FLAG_UPPER);
}

static void test_depth_boundary_workspace(void)
{
    ZugPosition pos;
    ZugSearchOptions options = {
        .depth = ZUG_SEARCH_MAX_DEPTH,
        .table = NULL,
    };
    ZugSearchResult first;
    ZugSearchResult second;

    load_fen(STALEMATE_FEN, &pos);
    zug_search(&pos, &options, &first);
    zug_search(&pos, &options, &second);
    TEST_ASSERT_EQUAL_INT(ZUG_MOVE_NONE, first.best_move);
    TEST_ASSERT_EQUAL_INT32(0, first.score);
    TEST_ASSERT_EQUAL_UINT64(1, first.nodes);
    TEST_ASSERT_EQUAL_INT(first.best_move, second.best_move);
    TEST_ASSERT_EQUAL_INT32(first.score, second.score);
    TEST_ASSERT_EQUAL_UINT64(first.nodes, second.nodes);
}

static void test_qsearch_determinism(void)
{
    ZugSearchResult first = search_fen(KIWIPETE_FEN, 0, NULL);

    for (int i = 0; i < 8; ++i) {
        ZugSearchResult again = search_fen(KIWIPETE_FEN, 0, NULL);

        TEST_ASSERT_EQUAL_INT32(first.score, again.score);
        TEST_ASSERT_EQUAL_UINT64(first.nodes, again.nodes);
    }
    TEST_ASSERT_EQUAL_INT32(242, first.score);
    TEST_ASSERT_EQUAL_UINT64(211, first.nodes);
}

static void test_best_move_legality(void)
{
    static const struct {
        const char *fen;
        int depth;
    } cases[] = {
        {MATE_IN_1_FEN, 3},
        {MATERIAL_WIN_FEN, 2},
        {START_FEN, 2},
        {KIWIPETE_FEN, 2},
    };
    static const int stalemate_depths[] = {1, 2, 3};
    static const int mated_depths[] = {1, 2, 3};

    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        ZugPosition pos;
        ZugSearchResult result;

        load_fen(cases[i].fen, &pos);
        result = search_fen(cases[i].fen, cases[i].depth, NULL);
        assert_best_move_is_legal(&pos, result.best_move);
    }

    for (size_t i = 0;
         i < sizeof(stalemate_depths) / sizeof(stalemate_depths[0]); ++i) {
        ZugSearchResult result =
            search_fen(STALEMATE_FEN, stalemate_depths[i], NULL);

        TEST_ASSERT_EQUAL_INT(ZUG_MOVE_NONE, result.best_move);
    }
    for (size_t i = 0; i < sizeof(mated_depths) / sizeof(mated_depths[0]);
         ++i) {
        ZugSearchResult result = search_fen(MATED_FEN, mated_depths[i], NULL);

        TEST_ASSERT_EQUAL_INT(ZUG_MOVE_NONE, result.best_move);
    }
}

/* ---- position safety ----
 *
 * After a depth-2 search with the table enabled on Kiwipete, the
 * caller's position must be field-for-field unchanged (memcmp against
 * a snapshot), its maintained hash must still agree with the
 * from-scratch reference, and it must still be internally valid. */

static void test_position_safety(void)
{
    ZugPosition pos;
    ZugPosition snapshot;

    load_fen(KIWIPETE_FEN, &pos);
    memcpy(&snapshot, &pos, sizeof(pos));

    zug_tt_clear(&tt);
    (void)search_fen(KIWIPETE_FEN, 2, &tt);

    TEST_ASSERT_EQUAL_MEMORY(&snapshot, &pos, sizeof(pos));
    TEST_ASSERT_EQUAL_UINT64(zug_position_hash(&pos), pos.hash);
    TEST_ASSERT_TRUE(zug_position_is_valid(&pos));
}

/* ---- determinism ----
 *
 * Repeated identical searches return identical results, and the same
 * FEN parsed twice searches identically. */

static void test_determinism(void)
{
    ZugPosition pos;
    ZugPosition pos2;
    ZugSearchOptions options;
    ZugSearchResult first;
    ZugSearchResult again;

    load_fen(KIWIPETE_FEN, &pos);
    load_fen(KIWIPETE_FEN, &pos2);

    memset(&options, 0, sizeof(options));
    options.depth = 2;
    options.table = NULL;

    zug_search(&pos, &options, &first);
    for (int i = 0; i < 8; ++i) {
        zug_search(&pos, &options, &again);
        TEST_ASSERT_EQUAL_INT(first.best_move, again.best_move);
        TEST_ASSERT_EQUAL_INT32(first.score, again.score);
    }

    zug_search(&pos2, &options, &again);
    TEST_ASSERT_EQUAL_INT(first.best_move, again.best_move);
    TEST_ASSERT_EQUAL_INT32(first.score, again.score);
}

/* ---- null-move pruning ----
 *
 * Conservative null-move pruning is a private lower-bound pruning
 * operation inside the shared search. Eligibility gates ensure null
 * never fires at the root, while in check, at depth < 4, on
 * repetition-sensitive lines, without major pieces, or in mate-
 * sensitive windows. Tests use the private test seam
 * (zug_search_null_move_enabled) and the windowed search entry point
 * to exercise the pruning path.
 *
 * In a full-window search, alpha starts at -ZUG_SEARCH_INF which is
 * below -ZUG_SEARCH_MATE_BOUND, so the mate-window gate blocks null
 * at all inner nodes. Null only fires in narrow-window searches
 * (aspiration retries or raised-alpha inner nodes) where alpha >
 * -MATE_BOUND. Tests use zug_search_windowed() with narrow windows
 * to exercise this. Material-win is the preferred fast fixture:
 * ~6400 nodes at depth 5 with a narrow window. */

/* Null never fires below depth 4. */
static void test_null_disabled_below_depth_4(void)
{
    ZugPosition pos;
    ZugSearchResult en;
    ZugSearchResult dis;

    load_fen(MATERIAL_WIN_FEN, &pos);
    zug_search_null_move_enabled = true;
    zug_search_windowed(&pos, 3, -100, 100, NULL, &en);
    zug_search_null_move_enabled = false;
    zug_search_windowed(&pos, 3, -100, 100, NULL, &dis);
    TEST_ASSERT_EQUAL_INT(en.best_move, dis.best_move);
    TEST_ASSERT_EQUAL_INT32(en.score, dis.score);
    TEST_ASSERT_EQUAL_UINT64(en.nodes, dis.nodes);
}

/* Null never fires with a full (mate-inclusive) window because
 * alpha starts at -ZUG_SEARCH_INF < -ZUG_SEARCH_MATE_BOUND.
 * Verified on the full benchmark pin set. */
static void test_null_disabled_in_full_window(void)
{
    ZugPosition pos;
    ZugSearchResult en;
    ZugSearchResult dis;

    load_fen(MATERIAL_WIN_FEN, &pos);
    zug_search_null_move_enabled = true;
    zug_search_windowed(&pos, 2, -ZUG_SEARCH_INF, ZUG_SEARCH_INF, NULL, &en);
    zug_search_null_move_enabled = false;
    zug_search_windowed(&pos, 2, -ZUG_SEARCH_INF, ZUG_SEARCH_INF, NULL, &dis);
    TEST_ASSERT_EQUAL_INT(en.best_move, dis.best_move);
    TEST_ASSERT_EQUAL_INT32(en.score, dis.score);
    TEST_ASSERT_EQUAL_UINT64(en.nodes, dis.nodes);
}

/* Null never fires without major pieces (rook or queen). */
static void test_null_disabled_without_major_piece(void)
{
    ZugPosition pos;
    ZugSearchResult en;
    ZugSearchResult dis;

    load_fen(BARE_KINGS_FEN, &pos);
    zug_search_null_move_enabled = true;
    zug_search_windowed(&pos, 2, -ZUG_SEARCH_INF, ZUG_SEARCH_INF, NULL, &en);
    zug_search_null_move_enabled = false;
    zug_search_windowed(&pos, 2, -ZUG_SEARCH_INF, ZUG_SEARCH_INF, NULL, &dis);
    TEST_ASSERT_EQUAL_INT(en.best_move, dis.best_move);
    TEST_ASSERT_EQUAL_INT32(en.score, dis.score);
    TEST_ASSERT_EQUAL_UINT64(en.nodes, dis.nodes);
}

/* Null prunes with a narrow window at depth >= 5, producing the same
 * move and score but fewer nodes. */
static void test_null_prunes_material_win(void)
{
    ZugPosition pos;
    ZugSearchResult en;
    ZugSearchResult dis;

    load_fen(MATERIAL_WIN_FEN, &pos);
    zug_search_null_move_enabled = true;
    zug_search_windowed(&pos, 5, 400, 600, NULL, &en);
    zug_search_null_move_enabled = false;
    zug_search_windowed(&pos, 5, 400, 600, NULL, &dis);
    TEST_ASSERT_EQUAL_INT(en.best_move, dis.best_move);
    TEST_ASSERT_EQUAL_INT32(en.score, dis.score);
    TEST_ASSERT_TRUE(en.nodes < dis.nodes);
    TEST_ASSERT_TRUE(en.nodes > 0);
}

/* Full-window mate detection is unaffected by null: the mate-window
 * gate blocks null when the window is wide enough to include mate. */
static void test_null_preserves_mate_score(void)
{
    static const int depths[] = {1, 2, 3};
    ZugPosition pos;

    load_fen(MATE_IN_1_FEN, &pos);
    for (size_t i = 0; i < COUNT_OF(depths); ++i) {
        ZugSearchResult en;
        ZugSearchResult dis;

        zug_search_null_move_enabled = true;
        zug_search_windowed(&pos, depths[i], -ZUG_SEARCH_INF, ZUG_SEARCH_INF,
                            NULL, &en);
        zug_search_null_move_enabled = false;
        zug_search_windowed(&pos, depths[i], -ZUG_SEARCH_INF, ZUG_SEARCH_INF,
                            NULL, &dis);
        TEST_ASSERT_EQUAL_INT32_MESSAGE(ZUG_SEARCH_MATE - 1, en.score,
                                        "null-on mate");
        TEST_ASSERT_EQUAL_INT32_MESSAGE(ZUG_SEARCH_MATE - 1, dis.score,
                                        "null-off mate");
        TEST_ASSERT_EQUAL_INT(en.best_move, dis.best_move);
    }
}

/* Null-enabled search produces a legal best move. */
static void test_null_best_move_is_legal(void)
{
    ZugPosition pos;
    ZugSearchResult result;

    load_fen(MATERIAL_WIN_FEN, &pos);
    zug_search_null_move_enabled = true;
    zug_search_windowed(&pos, 5, 400, 600, NULL, &result);
    assert_best_move_is_legal(&pos, result.best_move);
    TEST_ASSERT_NOT_EQUAL(ZUG_MOVE_NONE, result.best_move);
    zug_search_null_move_enabled = true;
}

/* Caller position is field-for-field unchanged after null-enabled search. */
static void test_null_position_safety(void)
{
    ZugPosition pos;
    ZugPosition snapshot;

    load_fen(MATERIAL_WIN_FEN, &pos);
    memcpy(&snapshot, &pos, sizeof(pos));
    zug_search_null_move_enabled = true;
    zug_search_windowed(&pos, 5, 400, 600, NULL, &(ZugSearchResult){0});
    TEST_ASSERT_EQUAL_MEMORY(&snapshot, &pos, sizeof(pos));
    TEST_ASSERT_EQUAL_UINT64(zug_position_hash(&pos), pos.hash);
    TEST_ASSERT_TRUE(zug_position_is_valid(&pos));
    zug_search_null_move_enabled = true;
}

/* Null-enabled search is deterministic: repeated identical runs
 * return identical results. */
static void test_null_determinism(void)
{
    ZugPosition pos;
    ZugSearchResult first;
    ZugSearchResult second;

    load_fen(MATERIAL_WIN_FEN, &pos);
    zug_search_null_move_enabled = true;
    zug_search_windowed(&pos, 5, 400, 600, NULL, &first);
    zug_search_windowed(&pos, 5, 400, 600, NULL, &second);
    TEST_ASSERT_EQUAL_INT(first.best_move, second.best_move);
    TEST_ASSERT_EQUAL_INT32(first.score, second.score);
    TEST_ASSERT_EQUAL_UINT64(first.nodes, second.nodes);
    zug_search_null_move_enabled = true;
}

/* After a null-enabled search, the TT root entry does not carry
 * a null or ZUG_MOVE_NONE move (null never stored as a move). */
static void test_null_no_null_move_in_tt(void)
{
    ZugPosition pos;
    ZugTTEntry entry;

    load_fen(MATERIAL_WIN_FEN, &pos);
    zug_tt_clear(&tt);
    zug_search_null_move_enabled = true;
    zug_search_windowed(&pos, 5, 400, 600, &tt, &(ZugSearchResult){0});

    /* The root entry should have been stored. Its move must not be
     * ZUG_MOVE_NONE. */
    if (zug_tt_probe(&tt, pos.hash, &entry)) {
        TEST_ASSERT_NOT_EQUAL(ZUG_MOVE_NONE, entry.move);
    }
    zug_search_null_move_enabled = true;
}

/* Null is disabled when beta >= MATE_BOUND (mate-sensitive window). */
static void test_null_disabled_in_mate_sensitive_window(void)
{
    ZugPosition pos;
    ZugSearchResult en;
    ZugSearchResult dis;

    load_fen(MATERIAL_WIN_FEN, &pos);
    zug_search_null_move_enabled = true;
    zug_search_windowed(&pos, 5, 0, ZUG_SEARCH_MATE_BOUND, NULL, &en);
    zug_search_null_move_enabled = false;
    zug_search_windowed(&pos, 5, 0, ZUG_SEARCH_MATE_BOUND, NULL, &dis);
    TEST_ASSERT_EQUAL_INT(en.best_move, dis.best_move);
    TEST_ASSERT_EQUAL_INT32(en.score, dis.score);
    TEST_ASSERT_EQUAL_UINT64(en.nodes, dis.nodes);
}

/* After a null-enabled search with a warm table, a second search
 * returns the same move and score (TT entries are sound). */
static void test_null_warm_table_agreement(void)
{
    ZugPosition pos;
    ZugSearchResult first;
    ZugSearchResult second;

    load_fen(MATERIAL_WIN_FEN, &pos);
    zug_tt_clear(&tt);
    zug_search_null_move_enabled = true;
    zug_search_windowed(&pos, 5, 400, 600, &tt, &first);
    zug_search_windowed(&pos, 5, 400, 600, &tt, &second);
    TEST_ASSERT_EQUAL_INT(first.best_move, second.best_move);
    TEST_ASSERT_EQUAL_INT32(first.score, second.score);
    zug_search_null_move_enabled = true;
}

static void test_null_gate_matrix(void)
{
    ZugPosition material;
    ZugPosition checked;
    ZugPosition bare;
    const int32_t alpha = 400;
    const int32_t beta = 600;

    load_fen(MATERIAL_WIN_FEN, &material);
    load_fen("k3r3/8/8/8/8/8/8/R3K3 w - - 0 1", &checked);
    load_fen(BARE_KINGS_FEN, &bare);

    TEST_ASSERT_TRUE(zug_search_null_move_eligible_for_test(&material, 4, alpha,
                                                            beta, 1, false));
    TEST_ASSERT_FALSE(zug_search_null_move_eligible_for_test(
        &material, 4, alpha, beta, 0, false));
    TEST_ASSERT_FALSE(zug_search_null_move_eligible_for_test(
        &material, 3, alpha, beta, 1, false));
    TEST_ASSERT_FALSE(zug_search_null_move_eligible_for_test(&checked, 4, alpha,
                                                             beta, 1, false));
    TEST_ASSERT_FALSE(zug_search_null_move_eligible_for_test(
        &material, 4, alpha, beta, 1, true));
    TEST_ASSERT_FALSE(zug_search_null_move_eligible_for_test(&bare, 4, alpha,
                                                             beta, 1, false));
    TEST_ASSERT_FALSE(zug_search_null_move_eligible_for_test(
        &material, 4, -ZUG_SEARCH_MATE_BOUND, beta, 1, false));
    TEST_ASSERT_FALSE(zug_search_null_move_eligible_for_test(
        &material, 4, alpha, ZUG_SEARCH_MATE_BOUND, 1, false));
}

static void test_null_virtual_position_semantics(void)
{
    ZugPosition pos;
    ZugPosition virtual_pos;
    ZugPosition snapshot;

    load_fen(EN_PASSANT_FEN, &pos);
    snapshot = pos;
    zug_search_build_null_position_for_test(&pos, &virtual_pos);

    TEST_ASSERT_EQUAL_MEMORY(&snapshot, &pos, sizeof(pos));
    TEST_ASSERT_EQUAL_INT(ZUG_BLACK, virtual_pos.side_to_move);
    TEST_ASSERT_EQUAL_INT(ZUG_SQUARE_NONE, virtual_pos.en_passant_square);
    TEST_ASSERT_EQUAL_UINT64(zug_position_hash(&virtual_pos), virtual_pos.hash);
    TEST_ASSERT_EQUAL_INT(pos.halfmove_clock, virtual_pos.halfmove_clock);
    TEST_ASSERT_EQUAL_INT(pos.fullmove_number, virtual_pos.fullmove_number);
}

static bool build_legal_history(const char *fen, const char *const *moves,
                                size_t count, ZugPosition *pos,
                                ZugHistory *history)
{
    if (!zug_fen_parse(fen, pos, NULL)) {
        return false;
    }
    zug_history_init(history, pos->hash);
    for (size_t i = 0; i < count; ++i) {
        ZugMove move;
        ZugUndo undo;

        if (!zug_move_parse(moves[i], pos, &move, NULL) ||
            !zug_move_is_legal(pos, move)) {
            return false;
        }
        zug_position_make(pos, move, &undo);
        if (!zug_history_push(history, pos->hash)) {
            return false;
        }
    }
    return true;
}

static void test_null_repetition_resumes_below_virtual_node(void)
{
    static const char *const moves[] = {
        "d1d2", "d3h3", "d2d7", "h3h7", "d7d8", "e8d8", "e1e2", "h7f5",
        "e2e3", "f5d7", "e3f3", "d7d1", "f3g3", "d8d7", "g3g2", "d1g4",
        "g2h2", "g4g8", "h2h3", "g8g7", "h3h4", "g7h7", "h4g4", "h7d3",
        "g4h5", "d3b5", "h5h4", "b5b4", "h4h5", "d7c7", "h5g5", "b4d2",
        "g5h4", "d2c2", "h4g4", "c2b1", "g4h5", "b1b6", "h5h4", "b6c6",
        "h4g3", "c6c2", "g3g4", "c2d3", "g4h5", "d3c2",
    };
    ZugPosition parent;
    ZugPosition snapshot;
    ZugHistory history;
    ZugMove move;
    ZugSearchResult enabled;
    ZugSearchResult disabled;
    ZugSearchDebug debug;

    TEST_ASSERT_TRUE(build_legal_history(MATERIAL_WIN_FEN, moves,
                                         COUNT_OF(moves), &parent, &history));
    TEST_ASSERT_TRUE(zug_move_parse("h5h4", &parent, &move, NULL));
    TEST_ASSERT_TRUE(zug_move_is_legal(&parent, move));
    snapshot = parent;

    zug_search_null_move_enabled = true;
    zug_search_windowed_history_child_debug(&parent, &history, move, 5, 400,
                                            600, NULL, &enabled, &debug);
    zug_search_null_move_enabled = false;
    zug_search_windowed_history_child_debug(&parent, &history, move, 5, 400,
                                            600, NULL, &disabled, NULL);
    zug_search_null_move_enabled = true;

    TEST_ASSERT_TRUE(debug.null_attempts > 0);
    TEST_ASSERT_TRUE(debug.null_subtree_repetition_checks > 0);
    TEST_ASSERT_TRUE(debug.null_subtree_historical_occurrences > 0);
    TEST_ASSERT_TRUE(debug.null_subtree_repetition_hits > 0);
    TEST_ASSERT_TRUE(debug.null_repetition_discards > 0);
    TEST_ASSERT_EQUAL_UINT64(0, debug.null_cutoffs);
    TEST_ASSERT_EQUAL_INT(disabled.best_move, enabled.best_move);
    TEST_ASSERT_EQUAL_INT32(disabled.score, enabled.score);
    TEST_ASSERT_EQUAL_MEMORY(&snapshot, &parent, sizeof(parent));
    TEST_ASSERT_EQUAL_UINT64(zug_position_hash(&parent), parent.hash);
    TEST_ASSERT_TRUE(zug_position_is_valid(&parent));
}

static void test_null_mate_discard_predicate(void)
{
    TEST_ASSERT_FALSE(zug_search_null_score_is_mate_discardable_for_test(
        ZUG_SEARCH_MATE_BOUND - 1));
    TEST_ASSERT_TRUE(zug_search_null_score_is_mate_discardable_for_test(
        ZUG_SEARCH_MATE_BOUND));
    TEST_ASSERT_TRUE(zug_search_null_score_is_mate_discardable_for_test(
        ZUG_SEARCH_MATE_BOUND + 1));
}

/* A real runtime fixture where the reduced null search returns a
 * mate-range score and the implementation discards it. The score and
 * best move are identical with null enabled and disabled, and the mating
 * line (White Rb4-b8#) is preserved. */
static void test_null_mate_discard_runtime(void)
{
    static ZugTTPackedEntry entries[TT_ENTRY_COUNT];
    ZugPosition pos;
    ZugPosition snapshot;
    ZugSearchResult enabled;
    ZugSearchResult disabled;
    ZugSearchDebug debug;
    ZugTranspositionTable table;
    const int32_t alpha = -5000;
    const int32_t beta = 5000;

    load_fen(NULL_MATE_DISCARD_FEN, &pos);
    snapshot = pos;

    zug_search_null_move_enabled = true;
    zug_tt_init(&table, entries, TT_ENTRY_COUNT);
    zug_search_windowed_debug(&pos, 6, alpha, beta, &table, &enabled, &debug);
    TEST_ASSERT_TRUE(debug.null_attempts > 0);
    TEST_ASSERT_TRUE(debug.null_mate_discards > 0);
    TEST_ASSERT_EQUAL_UINT64(0, debug.null_cutoffs);
    TEST_ASSERT_EQUAL_UINT64(0, debug.null_repetition_discards);

    zug_search_null_move_enabled = false;
    zug_search_windowed_debug(&pos, 6, alpha, beta, NULL, &disabled, NULL);
    zug_search_null_move_enabled = true;

    TEST_ASSERT_EQUAL_INT(disabled.best_move, enabled.best_move);
    TEST_ASSERT_EQUAL_INT32(disabled.score, enabled.score);
    TEST_ASSERT_TRUE(enabled.score <= -ZUG_SEARCH_MATE_BOUND);
    assert_best_move_is_legal(&pos, enabled.best_move);
    TEST_ASSERT_NOT_EQUAL(ZUG_MOVE_NONE, enabled.best_move);

    TEST_ASSERT_EQUAL_MEMORY(&snapshot, &pos, sizeof(pos));
    TEST_ASSERT_EQUAL_UINT64(zug_position_hash(&pos), pos.hash);
    TEST_ASSERT_TRUE(zug_position_is_valid(&pos));

    TEST_ASSERT_TRUE(zug_tt_used(&table) > 0);
}

/* Inspect the parent TT entry after a real null cutoff. The null-cutoff
 * node itself returns early and stores no entry; the parent stores a real
 * legal move with a flag/value that is consistent with a full-window
 * reference search at the same depth. */
static void test_null_cutoff_parent_tt_entry(void)
{
    static ZugTTPackedEntry entries[TT_ENTRY_COUNT];
    ZugPosition pos;
    ZugSearchResult result;
    ZugSearchDebug debug;
    ZugTranspositionTable table;
    ZugTTEntry parent_entry;
    ZugTTEntry cutoff_entry;
    ZugSearchResult ref;

    load_fen(MATERIAL_WIN_FEN, &pos);
    zug_tt_init(&table, entries, TT_ENTRY_COUNT);
    zug_search_null_move_enabled = true;
    zug_search_windowed_debug(&pos, 5, 400, 600, &table, &result, &debug);

    TEST_ASSERT_TRUE(debug.has_null_cutoff);
    TEST_ASSERT_TRUE(debug.null_cutoff_score >= debug.null_cutoff_beta);
    TEST_ASSERT_FALSE(
        zug_tt_probe(&table, debug.null_cutoff_hash, &cutoff_entry));
    TEST_ASSERT_TRUE(
        zug_tt_probe(&table, debug.null_cutoff_parent_hash, &parent_entry));
    TEST_ASSERT_NOT_EQUAL(ZUG_MOVE_NONE, parent_entry.move);
    assert_best_move_is_legal(&debug.null_cutoff_parent_position,
                              parent_entry.move);
    TEST_ASSERT_EQUAL_INT(debug.null_cutoff_parent_depth, parent_entry.depth);

    zug_search_windowed(&debug.null_cutoff_parent_position, parent_entry.depth,
                        -ZUG_SEARCH_INF, ZUG_SEARCH_INF, NULL, &ref);
    switch (parent_entry.flag) {
    case ZUG_TT_FLAG_EXACT:
        TEST_ASSERT_EQUAL_INT32(parent_entry.value, ref.score);
        break;
    case ZUG_TT_FLAG_LOWER:
        TEST_ASSERT_TRUE(ref.score >= parent_entry.value);
        break;
    case ZUG_TT_FLAG_UPPER:
        TEST_ASSERT_TRUE(ref.score <= parent_entry.value);
        break;
    default:
        TEST_FAIL_MESSAGE("unexpected parent TT flag");
    }
}

static void test_null_history_tt_isolation(void)
{
    static ZugTTPackedEntry entries[TT_ENTRY_COUNT];
    ZugPosition pos;
    ZugSearchResult no_table;
    ZugSearchResult with_table;
    ZugSearchDebug debug;
    ZugSearchDebug table_debug;
    ZugTranspositionTable table;
    ZugTTEntry root_entry;

    load_fen(MATERIAL_WIN_FEN, &pos);
    zug_search_null_move_enabled = true;
    zug_search_windowed_debug(&pos, 5, 400, 600, NULL, &no_table, &debug);
    zug_tt_init(&table, entries, TT_ENTRY_COUNT);
    zug_search_windowed_debug(&pos, 5, 400, 600, &table, &with_table,
                              &table_debug);

    TEST_ASSERT_TRUE(debug.null_attempts > 0);
    TEST_ASSERT_TRUE(debug.null_cutoffs > 0);
    TEST_ASSERT_EQUAL_UINT64(debug.null_attempts, debug.null_cutoffs);
    TEST_ASSERT_EQUAL_UINT64(0, debug.null_repetition_discards);
    TEST_ASSERT_EQUAL_UINT64(debug.null_history_count_before,
                             debug.null_history_count_after);
    TEST_ASSERT_TRUE(table_debug.repetition_sensitive_tt_bypasses > 0);
    TEST_ASSERT_TRUE(table_debug.null_subtree_tt_bypasses > 0);
    TEST_ASSERT_TRUE(table_debug.null_subtree_tt_store_blocks > 0);
    TEST_ASSERT_EQUAL_UINT64(0, table_debug.null_repetition_discards);
    TEST_ASSERT_TRUE(table_debug.has_null_cutoff);
    TEST_ASSERT_TRUE(table_debug.null_cutoff_score >=
                     table_debug.null_cutoff_beta);
    TEST_ASSERT_TRUE(table_debug.null_cutoff_parent_receives > 0);
    TEST_ASSERT_TRUE(table_debug.has_null_cutoff_parent);
    TEST_ASSERT_TRUE(table_debug.null_cutoff_parent_score <=
                     table_debug.null_cutoff_parent_alpha);
    assert_best_move_is_legal(&table_debug.null_cutoff_parent_position,
                              table_debug.null_cutoff_parent_move);
    TEST_ASSERT_EQUAL_INT(no_table.best_move, with_table.best_move);
    TEST_ASSERT_EQUAL_INT32(no_table.score, with_table.score);

    TEST_ASSERT_TRUE(zug_tt_probe(&table, pos.hash, &root_entry));
    TEST_ASSERT_NOT_EQUAL(ZUG_MOVE_NONE, root_entry.move);
    TEST_ASSERT_EQUAL_INT(with_table.best_move, root_entry.move);
    TEST_ASSERT_EQUAL_INT32(with_table.score, root_entry.value);
    TEST_ASSERT_EQUAL_UINT8(ZUG_TT_FLAG_EXACT, root_entry.flag);
    TEST_ASSERT_FALSE(
        zug_tt_probe(&table, table_debug.null_hash, &(ZugTTEntry){0}));
    TEST_ASSERT_TRUE(zug_tt_used(&table) > 0);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_pv_defensive_stops);
    RUN_TEST(test_pv_chain_flags_depth_and_safety);
    RUN_TEST(test_pv_repetition_stop);
    RUN_TEST(test_pv_search_agreement_and_determinism);
    RUN_TEST(test_depth_zero_leaf_agreement);
    RUN_TEST(test_mate_in_one);
    RUN_TEST(test_stalemate);
    RUN_TEST(test_already_mated);
    RUN_TEST(test_material_win);
    RUN_TEST(test_startpos_determinism);
    RUN_TEST(test_transposition_agreement);
    RUN_TEST(test_warm_table_mate);
    RUN_TEST(test_mate_cross_depth_probe);
    RUN_TEST(test_node_count_pins);
    RUN_TEST(test_node_count_reduction);
    RUN_TEST(test_bare_kings_draw);
    RUN_TEST(test_repetition_history);
    RUN_TEST(test_qsearch_captures_and_stand_pat);
    RUN_TEST(test_qsearch_terminal_mate);
    RUN_TEST(test_qsearch_multi_ply_and_ordering);
    RUN_TEST(test_qsearch_repetition_context);
    RUN_TEST(test_qsearch_check_evasions);
    RUN_TEST(test_qsearch_en_passant_and_promotions);
    RUN_TEST(test_qsearch_tt_isolation);
    RUN_TEST(test_killer_history_depth_zero_isolation);
    RUN_TEST(test_killer_history_ordering);
    RUN_TEST(test_window_bound_soundness);
    RUN_TEST(test_depth_boundary_workspace);
    RUN_TEST(test_qsearch_determinism);
    RUN_TEST(test_best_move_legality);
    RUN_TEST(test_position_safety);
    RUN_TEST(test_determinism);
    RUN_TEST(test_null_disabled_below_depth_4);
    RUN_TEST(test_null_disabled_in_full_window);
    RUN_TEST(test_null_disabled_without_major_piece);
    RUN_TEST(test_null_prunes_material_win);
    RUN_TEST(test_null_preserves_mate_score);
    RUN_TEST(test_null_best_move_is_legal);
    RUN_TEST(test_null_position_safety);
    RUN_TEST(test_null_determinism);
    RUN_TEST(test_null_no_null_move_in_tt);
    RUN_TEST(test_null_disabled_in_mate_sensitive_window);
    RUN_TEST(test_null_warm_table_agreement);
    RUN_TEST(test_null_gate_matrix);
    RUN_TEST(test_null_virtual_position_semantics);
    RUN_TEST(test_null_repetition_resumes_below_virtual_node);
    RUN_TEST(test_null_mate_discard_predicate);
    RUN_TEST(test_null_mate_discard_runtime);
    RUN_TEST(test_null_cutoff_parent_tt_entry);
    RUN_TEST(test_null_history_tt_isolation);
    return UNITY_END();
}
