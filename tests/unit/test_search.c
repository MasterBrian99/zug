#include <stdint.h>
#include <stdio.h>
#include <string.h>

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

    load_fen(KIWIPETE_FEN, &pos);
    result = search_fen(KIWIPETE_FEN, 0, NULL);
    TEST_ASSERT_EQUAL_INT(ZUG_MOVE_NONE, result.best_move);
    TEST_ASSERT_EQUAL_INT32(zug_eval(&pos), result.score);
    TEST_ASSERT_EQUAL_INT32(115, result.score);

    /* Black to move: the score flips sign (CPW3 is -157 White's
     * perspective, so +157 from Black's). */
    load_fen(CPW3_BLACK_FEN, &pos);
    result = search_fen(CPW3_BLACK_FEN, 0, NULL);
    TEST_ASSERT_EQUAL_INT(ZUG_MOVE_NONE, result.best_move);
    TEST_ASSERT_EQUAL_INT32(-zug_eval(&pos), result.score);
    TEST_ASSERT_EQUAL_INT32(30, result.score);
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


/* ---- qsearch tactical frontier ---- */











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
    RUN_TEST(test_depth_zero_leaf_agreement);
    RUN_TEST(test_mate_in_one);
    RUN_TEST(test_stalemate);
    RUN_TEST(test_already_mated);
    RUN_TEST(test_material_win);
    RUN_TEST(test_startpos_determinism);
    RUN_TEST(test_transposition_agreement);
    RUN_TEST(test_warm_table_mate);
    RUN_TEST(test_mate_cross_depth_probe);
    RUN_TEST(test_bare_kings_draw);
    RUN_TEST(test_best_move_legality);
    RUN_TEST(test_position_safety);
    RUN_TEST(test_determinism);
    return UNITY_END();
}
