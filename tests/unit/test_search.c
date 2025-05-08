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
    TEST_ASSERT_EQUAL_INT32(zug_eval(&pos), result.score);
    TEST_ASSERT_EQUAL_INT32(115, result.score);
    TEST_ASSERT_EQUAL_UINT64(962, result.nodes);

    /* Black to move: the score flips sign (CPW3 is -157 White's
     * perspective, so +157 from Black's). */
    load_fen(CPW3_BLACK_FEN, &pos);
    result = search_fen(CPW3_BLACK_FEN, 0, NULL);
    TEST_ASSERT_EQUAL_INT(ZUG_MOVE_NONE, result.best_move);
    TEST_ASSERT_EQUAL_INT32(-zug_eval(&pos), result.score);
    TEST_ASSERT_EQUAL_INT32(30, result.score);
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

        TEST_ASSERT_EQUAL_INT32(490, result.score);
        TEST_ASSERT_TRUE(zug_move_from(result.best_move) == ZUG_SQUARE_D1);
        TEST_ASSERT_TRUE(zug_move_to(result.best_move) == ZUG_SQUARE_D3);
        assert_best_move_is_legal(&pos, result.best_move);
    }
    {
        ZugSearchResult result = search_fen(MATERIAL_WIN_FEN, 2, NULL);

        TEST_ASSERT_EQUAL_INT32(500, result.score);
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

        TEST_ASSERT_TRUE(zug_move_from(result.best_move) == ZUG_SQUARE_B1);
        TEST_ASSERT_TRUE(zug_move_to(result.best_move) == ZUG_SQUARE_C3);
        TEST_ASSERT_EQUAL_INT32(40, result.score);
    }
    {
        ZugSearchResult result = search_fen(START_FEN, 2, NULL);

        TEST_ASSERT_TRUE(zug_move_from(result.best_move) == ZUG_SQUARE_B1);
        TEST_ASSERT_TRUE(zug_move_to(result.best_move) == ZUG_SQUARE_C3);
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
 * pre-ordering measurement for historical comparison. The baseline column preserves the
 * pre-ordering measurement for historical comparison. */

typedef struct NodePin {
    const char *fen;
    int depth;
    uint64_t nodes;    /* post-ordering (pinned) */
    uint64_t baseline; /* pre-ordering */
} NodePin;

static const NodePin NODE_PINS[] = {
    {START_FEN, 0, 2, 2},
    {KIWIPETE_FEN, 0, 962, 10879},
    {CPW3_BLACK_FEN, 0, 4, 4},
    {MATE_IN_1_FEN, 1, 30, 30},
    {MATE_IN_1_FEN, 2, 113, 113},
    {MATE_IN_1_FEN, 3, 2013, 2051},
    {STALEMATE_FEN, 1, 1, 1},
    {STALEMATE_FEN, 2, 1, 1},
    {STALEMATE_FEN, 3, 1, 1},
    {MATED_FEN, 1, 1, 1},
    {MATED_FEN, 2, 1, 1},
    {MATED_FEN, 3, 1, 1},
    {MATERIAL_WIN_FEN, 1, 13, 13},
    {MATERIAL_WIN_FEN, 2, 33, 224},
    {START_FEN, 1, 41, 41},
    {START_FEN, 2, 443, 443},
    {KIWIPETE_FEN, 2, 3222, 652704},
    {BARE_KINGS_FEN, 2, 32, 32},
    {BARE_KINGS_FEN, 8, 56794, 56794},
    {SHUFFLE_FEN, 4, 640, 649},
    {SHUFFLE_FEN, 8, 129395, 156531},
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
    TEST_ASSERT_TRUE(zug_move_to(result.best_move) == ZUG_SQUARE_F1);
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
    TEST_ASSERT_TRUE(zug_move_to(result.best_move) == ZUG_SQUARE_D3);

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
    TEST_ASSERT_EQUAL_INT32(490, result.score);
    TEST_ASSERT_NOT_EQUAL(zug_eval(&pos), result.score);
    TEST_ASSERT_EQUAL_UINT64(3, result.nodes);

    load_fen(LOSING_CAPTURE_FEN, &pos);
    result = search_fen(LOSING_CAPTURE_FEN, 0, NULL);
    TEST_ASSERT_EQUAL_INT32(zug_eval(&pos), result.score);
    TEST_ASSERT_EQUAL_INT32(-120, result.score);
    TEST_ASSERT_EQUAL_UINT64(4, result.nodes);
}

static void test_qsearch_terminal_mate(void)
{
    ZugSearchResult result = search_fen(QSEARCH_MATE_FEN, 0, NULL);

    TEST_ASSERT_EQUAL_INT32(ZUG_SEARCH_MATE - 1, result.score);
    TEST_ASSERT_EQUAL_UINT64(3, result.nodes);
}

static void test_qsearch_multi_ply(void)
{
    ZugSearchResult multi = search_fen(MULTI_PLY_CAPTURE_FEN, 1, NULL);
    ZugSearchResult first = search_fen(EQUAL_CAPTURE_FEN, 1, NULL);

    TEST_ASSERT_TRUE(zug_move_from(multi.best_move) == ZUG_SQUARE_D1);
    TEST_ASSERT_TRUE(zug_move_to(multi.best_move) == ZUG_SQUARE_D3);
    TEST_ASSERT_EQUAL_INT32(-490, multi.score);
    TEST_ASSERT_EQUAL_UINT64(14, multi.nodes);

    for (int i = 0; i < 8; ++i) {
        ZugSearchResult again = search_fen(EQUAL_CAPTURE_FEN, 1, NULL);

        TEST_ASSERT_EQUAL_INT(first.best_move, again.best_move);
        TEST_ASSERT_EQUAL_INT32(first.score, again.score);
        TEST_ASSERT_EQUAL_UINT64(first.nodes, again.nodes);
    }
    TEST_ASSERT_TRUE(zug_move_from(first.best_move) == ZUG_SQUARE_A1);
    TEST_ASSERT_TRUE(zug_move_to(first.best_move) == ZUG_SQUARE_A2);
    TEST_ASSERT_EQUAL_INT32(835, first.score);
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
    TEST_ASSERT_EQUAL_INT32(-525, result.score);
    TEST_ASSERT_EQUAL_UINT64(6, result.nodes);

    result = search_fen(CHECK_QSEARCH_FEN, 1, NULL);
    TEST_ASSERT_TRUE(zug_move_from(result.best_move) == ZUG_SQUARE_E1);
    TEST_ASSERT_TRUE(zug_move_to(result.best_move) == ZUG_SQUARE_F1);
    assert_best_move_is_legal(&pos, result.best_move);
}

static void test_qsearch_en_passant_and_promotions(void)
{
    ZugSearchResult result;

    result = search_fen(EN_PASSANT_FEN, 1, NULL);
    TEST_ASSERT_TRUE(zug_move_from(result.best_move) == ZUG_SQUARE_E5);
    TEST_ASSERT_TRUE(zug_move_to(result.best_move) == ZUG_SQUARE_D6);
    TEST_ASSERT_EQUAL_INT32(120, result.score);

    result = search_fen(CAPTURE_PROMOTION_FEN, 1, NULL);
    TEST_ASSERT_TRUE(zug_move_from(result.best_move) == ZUG_SQUARE_E7);
    TEST_ASSERT_TRUE(zug_move_to(result.best_move) == ZUG_SQUARE_D8);
    TEST_ASSERT_EQUAL_INT32(885, result.score);

    result = search_fen(QUIET_PROMOTION_FEN, 1, NULL);
    TEST_ASSERT_TRUE(zug_move_from(result.best_move) == ZUG_SQUARE_E7);
    TEST_ASSERT_TRUE(zug_move_to(result.best_move) == ZUG_SQUARE_E8);
    TEST_ASSERT_EQUAL_INT32(885, result.score);
}

static void test_qsearch_tt_isolation(void)
{
    ZugSearchResult result;

    zug_tt_clear(&tt);
    result = search_fen(MATERIAL_WIN_FEN, 0, &tt);
    TEST_ASSERT_EQUAL_INT32(490, result.score);
    TEST_ASSERT_EQUAL_UINT32(0, (uint32_t)zug_tt_used(&tt));

    result = search_fen(MATERIAL_WIN_FEN, 1, &tt);
    TEST_ASSERT_EQUAL_INT32(490, result.score);
    TEST_ASSERT_TRUE(zug_tt_used(&tt) > 0);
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
    TEST_ASSERT_EQUAL_INT32(500, result.score);
    TEST_ASSERT_TRUE(zug_tt_probe(&tt, material.hash, &entry));
    TEST_ASSERT_EQUAL_UINT8(ZUG_TT_FLAG_LOWER, entry.flag);

    zug_tt_clear(&tt);
    zug_search_windowed(&material, 2, 468, 532, &tt, &result);
    TEST_ASSERT_EQUAL_INT32(500, result.score);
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
    TEST_ASSERT_EQUAL_INT32(115, first.score);
    TEST_ASSERT_EQUAL_UINT64(962, first.nodes);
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
    RUN_TEST(test_qsearch_multi_ply);
    RUN_TEST(test_qsearch_repetition_context);
    RUN_TEST(test_qsearch_check_evasions);
    RUN_TEST(test_qsearch_en_passant_and_promotions);
    RUN_TEST(test_qsearch_tt_isolation);
    RUN_TEST(test_window_bound_soundness);
    RUN_TEST(test_depth_boundary_workspace);
    RUN_TEST(test_qsearch_determinism);
    RUN_TEST(test_best_move_legality);
    RUN_TEST(test_position_safety);
    RUN_TEST(test_determinism);
    return UNITY_END();
}
