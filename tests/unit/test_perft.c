#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "unity.h"
#include "zug/fen.h"
#include "zug/legal.h"
#include "zug/move.h"
#include "zug/movegen.h"
#include "zug/perft.h"
#include "zug/position.h"
#include "zug/types.h"

#define COUNT_OF(array) (sizeof(array) / sizeof((array)[0]))

#define START_FEN "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"
#define KIWIPETE_FEN                                                           \
    "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1"
#define CPW3_FEN "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1"
#define CPW4_FEN                                                               \
    "r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1"
#define CPW5_FEN "rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8"
#define CPW6_FEN                                                               \
    "r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10"

/* Published perft reference values (Chess Programming Wiki Perft
 * Results page), depths 0..5; depth 0 is 1 by definition. The values
 * are the trusted oracle for the legality filter: a mismatch is a
 * filter bug, never a reason to change the table. */
typedef struct PerftReference {
    const char *name;
    const char *fen;
    uint64_t nodes[6];
    int max_depth;
} PerftReference;

static const PerftReference REFERENCES[] = {
    {"startpos", START_FEN, {1, 20, 400, 8902, 197281, 4865609}, 5},
    {"kiwipete", KIWIPETE_FEN, {1, 48, 2039, 97862, 4085603, 0}, 4},
    {"cpw3", CPW3_FEN, {1, 14, 191, 2812, 43238, 674624}, 5},
    {"cpw4", CPW4_FEN, {1, 6, 264, 9467, 422333, 0}, 3},
    {"cpw5", CPW5_FEN, {1, 44, 1486, 62379, 2103487, 0}, 4},
    {"cpw6", CPW6_FEN, {1, 46, 2079, 89890, 3894594, 0}, 3},
};

void setUp(void) {}

void tearDown(void) {}

static void load_fen(const char *fen, ZugPosition *pos)
{
    ZugFenError error = ZUG_FEN_OK;

    TEST_ASSERT_TRUE_MESSAGE(zug_fen_parse(fen, pos, &error), fen);
    TEST_ASSERT_EQUAL_INT(ZUG_FEN_OK, error);
}

/* ---- published reference values ---- */

static void test_reference_depths(void)
{
    for (size_t i = 0; i < COUNT_OF(REFERENCES); ++i) {
        const PerftReference *ref = &REFERENCES[i];
        ZugPosition pos;
        int max = ref->max_depth;

        load_fen(ref->fen, &pos);
        for (int depth = 0; depth <= max; ++depth) {
            uint64_t nodes = zug_perft(&pos, depth);

            TEST_ASSERT_EQUAL_UINT64_MESSAGE(ref->nodes[depth], nodes,
                                             ref->name);
        }
    }
}

/* ---- perft(0) is one leaf ---- */

static void test_depth_zero_is_one(void)
{
    for (size_t i = 0; i < COUNT_OF(REFERENCES); ++i) {
        const PerftReference *ref = &REFERENCES[i];
        ZugPosition pos;

        load_fen(ref->fen, &pos);
        TEST_ASSERT_EQUAL_UINT64_MESSAGE(1, zug_perft(&pos, 0), ref->name);
    }
}

/* ---- perft divide sums to perft ---- */

typedef struct DivideCollector {
    char names[64][ZUG_MOVE_NAME_SIZE];
    uint64_t counts[64];
    size_t count;
    uint64_t sum;
} DivideCollector;

static int collect_divide(const char *uci_name, uint64_t count, void *user)
{
    DivideCollector *collector = (DivideCollector *)user;

    TEST_ASSERT_TRUE(collector->count < COUNT_OF(collector->counts));
    TEST_ASSERT_TRUE(strlen(uci_name) < ZUG_MOVE_NAME_SIZE);
    snprintf(collector->names[collector->count], ZUG_MOVE_NAME_SIZE, "%s",
             uci_name);
    collector->counts[collector->count] = count;
    collector->sum += count;
    ++collector->count;
    return 0;
}

static void test_divide_sums_to_perft(void)
{
    ZugPosition pos;
    DivideCollector collector;

    memset(&collector, 0, sizeof(collector));
    zug_position_startpos(&pos);

    /* Depth 2: 20 root moves, 20 nodes each (the published divide),
     * summing to 400. */
    zug_perft_divide(&pos, 2, collect_divide, &collector);
    TEST_ASSERT_EQUAL_UINT64(20, (uint64_t)collector.count);
    TEST_ASSERT_EQUAL_UINT64(400, collector.sum);
    TEST_ASSERT_EQUAL_UINT64(400, zug_perft(&pos, 2));
    for (size_t i = 0; i < collector.count; ++i) {
        TEST_ASSERT_EQUAL_UINT64_MESSAGE(20, collector.counts[i],
                                         collector.names[i]);
    }

    /* Depth 3: sums to 8902. */
    memset(&collector, 0, sizeof(collector));
    zug_perft_divide(&pos, 3, collect_divide, &collector);
    TEST_ASSERT_EQUAL_UINT64(20, (uint64_t)collector.count);
    TEST_ASSERT_EQUAL_UINT64(8902, collector.sum);
}

/* ---- determinism ---- */

static void test_determinism(void)
{
    for (size_t i = 0; i < COUNT_OF(REFERENCES); ++i) {
        const PerftReference *ref = &REFERENCES[i];
        ZugPosition pos;
        int depth = ref->max_depth < 3 ? ref->max_depth : 3;

        load_fen(ref->fen, &pos);
        TEST_ASSERT_EQUAL_UINT64_MESSAGE(zug_perft(&pos, depth),
                                         zug_perft(&pos, depth), ref->name);
        TEST_ASSERT_EQUAL_UINT64_MESSAGE(zug_perft(&pos, depth - 1),
                                         zug_perft(&pos, depth - 1), ref->name);
    }
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_reference_depths);
    RUN_TEST(test_depth_zero_is_one);
    RUN_TEST(test_divide_sums_to_perft);
    RUN_TEST(test_determinism);
    return UNITY_END();
}
