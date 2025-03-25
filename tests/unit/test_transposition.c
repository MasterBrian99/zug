#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "unity.h"
#include "zug/fen.h"
#include "zug/hash.h"
#include "zug/legal.h"
#include "zug/move.h"
#include "zug/movegen.h"
#include "zug/position.h"
#include "zug/transposition.h"
#include "zug/types.h"

#define COUNT_OF(array) (sizeof(array) / sizeof((array)[0]))

#define START_FEN "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"
#define KIWIPETE_FEN                                                           \
    "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1"

#define TABLE_16 16u
#define TABLE_1024 1024u
#define WALK_ENTRIES (1u << 16)

static ZugTTPackedEntry g_entries_16[TABLE_16];
static ZugTTPackedEntry g_entries_1024[TABLE_1024];
static ZugTTPackedEntry g_entries_walk[WALK_ENTRIES];

void setUp(void) {}

void tearDown(void) {}

static void load_fen(const char *fen, ZugPosition *pos)
{
    ZugFenError error = ZUG_FEN_OK;

    TEST_ASSERT_TRUE_MESSAGE(zug_fen_parse(fen, pos, &error), fen);
    TEST_ASSERT_EQUAL_INT(ZUG_FEN_OK, error);
}

/* A few representative moves for the opaque payload slots. */
static ZugMove sample_move_a(void)
{
    return zug_move_make(ZUG_SQUARE_E2, ZUG_SQUARE_E4,
                         ZUG_MOVE_KIND_DOUBLE_PUSH, ZUG_PIECE_TYPE_NONE);
}

static ZugMove sample_move_b(void)
{
    return zug_move_make(ZUG_SQUARE_E7, ZUG_SQUARE_E8, ZUG_MOVE_KIND_PROMOTION,
                         ZUG_QUEEN);
}

/* ---- init and miss semantics ---- */

static void test_init_and_miss(void)
{
    static const uint64_t hashes[] = {
        0, /* zero is a valid key, not the empty marker */
        1,
        0x33c0c7a783c11083, /* the startpos hash */
        UINT64_MAX,
    };
    ZugTranspositionTable tt;

    zug_tt_init(&tt, g_entries_16, TABLE_16);
    TEST_ASSERT_EQUAL_UINT64(TABLE_16 - 1, (uint64_t)tt.mask);
    TEST_ASSERT_EQUAL_UINT64(20, (uint64_t)zug_tt_entry_storage_size());
    TEST_ASSERT_EQUAL_UINT8(0, tt.generation);
    TEST_ASSERT_EQUAL_UINT64(0, (uint64_t)zug_tt_used(&tt));

    /* Init writes every entry to a deterministic empty representation. */
    for (size_t i = 0; i < TABLE_16; ++i) {
        bool all_zero = true;

        for (size_t byte = 0; byte < sizeof(g_entries_16[i].bytes); ++byte) {
            all_zero = all_zero && g_entries_16[i].bytes[byte] == 0;
        }
        TEST_ASSERT_TRUE(all_zero);
    }

    for (size_t i = 0; i < COUNT_OF(hashes); ++i) {
        ZugTTEntry out;

        TEST_ASSERT_FALSE(zug_tt_probe(&tt, hashes[i], &out));
    }
}

/* ---- store/probe round trip ---- */

static void test_round_trip(void)
{
    static const ZugTTFlag flags[] = {
        ZUG_TT_FLAG_EXACT,
        ZUG_TT_FLAG_LOWER,
        ZUG_TT_FLAG_UPPER,
    };
    struct Payload {
        uint64_t hash; /* distinct low bits in a 1024-slot table */
        ZugMove move;
        int32_t value;
        int16_t depth;
    } payloads[] = {
        {0, ZUG_MOVE_NONE, 0, 0},
        {1, ZUG_MOVE_NONE, 1, 1},
        {2, ZUG_MOVE_NONE, -1, 200},
        {100, sample_move_a(), INT32_MAX, 16},
        {200, sample_move_b(), INT32_MIN, 0},
        {300, ZUG_MOVE_NONE, 12345, INT16_MAX},
        {0x33c0c7a783c11083, sample_move_a(), -98765, 3},
        {UINT64_MAX, sample_move_b(), 42, 7},
    };
    ZugTranspositionTable tt;

    zug_tt_init(&tt, g_entries_1024, TABLE_1024);

    for (size_t f = 0; f < COUNT_OF(flags); ++f) {
        for (size_t p = 0; p < COUNT_OF(payloads); ++p) {
            ZugTTEntry out;

            zug_tt_store(&tt, payloads[p].hash, payloads[p].move,
                         payloads[p].value, payloads[p].depth, flags[f]);
            TEST_ASSERT_TRUE(zug_tt_probe(&tt, payloads[p].hash, &out));
            TEST_ASSERT_EQUAL_UINT64(payloads[p].hash, out.key);
            TEST_ASSERT_EQUAL_UINT32((uint32_t)payloads[p].move,
                                     (uint32_t)out.move);
            TEST_ASSERT_EQUAL_INT(payloads[p].value, out.value);
            TEST_ASSERT_EQUAL_INT(payloads[p].depth, (int)out.depth);
            TEST_ASSERT_EQUAL_UINT8((uint8_t)flags[f], out.flag);
            TEST_ASSERT_EQUAL_UINT8(tt.generation, out.generation);
        }
    }

    /* The generation counter itself is stored and returned. */
    zug_tt_new_generation(&tt);
    TEST_ASSERT_EQUAL_UINT8(1, tt.generation);
    zug_tt_store(&tt, 400, ZUG_MOVE_NONE, 5, 2, ZUG_TT_FLAG_EXACT);
    {
        ZugTTEntry out;

        TEST_ASSERT_TRUE(zug_tt_probe(&tt, 400, &out));
        TEST_ASSERT_EQUAL_UINT8(1, out.generation);
    }
}

/* ---- deterministic indexing and table determinism ---- */

/* Two identically-sized tables driven by the identical store sequence
 * must end up field-for-field identical, on every run. */
static void test_table_determinism(void)
{
    static ZugTTPackedEntry entries_a[TABLE_1024];
    static ZugTTPackedEntry entries_b[TABLE_1024];
    ZugTranspositionTable a;
    ZugTranspositionTable b;

    zug_tt_init(&a, entries_a, TABLE_1024);
    zug_tt_init(&b, entries_b, TABLE_1024);

    for (uint64_t i = 0; i < 500; ++i) {
        zug_tt_store(&a, i, sample_move_a(), (int32_t)i, (int16_t)(i % 7),
                     (i % 2 == 0) ? ZUG_TT_FLAG_EXACT : ZUG_TT_FLAG_LOWER);
        zug_tt_store(&b, i, sample_move_a(), (int32_t)i, (int16_t)(i % 7),
                     (i % 2 == 0) ? ZUG_TT_FLAG_EXACT : ZUG_TT_FLAG_LOWER);
    }
    zug_tt_new_generation(&a);
    zug_tt_new_generation(&b);
    /* A few colliding stores (i and i + 1024 share a slot) to exercise
     * the replacement cases identically in both tables. */
    for (uint64_t i = 0; i < 50; ++i) {
        uint64_t hash = i + 1024;

        zug_tt_store(&a, hash, ZUG_MOVE_NONE, 9000, 9, ZUG_TT_FLAG_UPPER);
        zug_tt_store(&b, hash, ZUG_MOVE_NONE, 9000, 9, ZUG_TT_FLAG_UPPER);
    }

    TEST_ASSERT_EQUAL_UINT64(a.mask, b.mask);
    TEST_ASSERT_EQUAL_UINT8(a.generation, b.generation);
    TEST_ASSERT_EQUAL_UINT64(zug_tt_used(&a), zug_tt_used(&b));
    TEST_ASSERT_EQUAL_MEMORY(entries_a, entries_b, sizeof(entries_a));

    /* The same hash probes identically from either table. */
    for (uint64_t hash = 0; hash < 600; ++hash) {
        ZugTTEntry out_a;
        ZugTTEntry out_b;
        bool hit_a = zug_tt_probe(&a, hash, &out_a);
        bool hit_b = zug_tt_probe(&b, hash, &out_b);

        TEST_ASSERT_EQUAL(hit_a, hit_b);
        if (hit_a) {
            TEST_ASSERT_EQUAL_UINT64(out_a.key, out_b.key);
            TEST_ASSERT_EQUAL_INT(out_a.value, out_b.value);
        }
    }
}

/* ---- collision behavior (constructed, deterministic) ---- */

/* h and h + TABLE_16 share a slot (adding the table size does not
 * change the low bits). */
static void test_collision_behavior(void)
{
    const uint64_t h = 0x1234; /* slot h & 15 == 4 */
    ZugTranspositionTable tt;

    zug_tt_init(&tt, g_entries_16, TABLE_16);
    TEST_ASSERT_EQUAL_UINT64(h & (TABLE_16 - 1),
                             (h + TABLE_16) & (TABLE_16 - 1));

    zug_tt_store(&tt, h, sample_move_a(), 100, 5, ZUG_TT_FLAG_EXACT);
    /* A deeper store of a colliding hash displaces the entry (case 4:
     * fresh collision, depth gate passes). */
    zug_tt_store(&tt, h + TABLE_16, sample_move_b(), 200, 7, ZUG_TT_FLAG_LOWER);
    {
        ZugTTEntry out;

        TEST_ASSERT_FALSE(zug_tt_probe(&tt, h, &out));
        TEST_ASSERT_TRUE(zug_tt_probe(&tt, h + TABLE_16, &out));
        TEST_ASSERT_EQUAL_UINT64(h + TABLE_16, out.key);
        TEST_ASSERT_EQUAL_UINT32((uint32_t)sample_move_b(), (uint32_t)out.move);
        TEST_ASSERT_EQUAL_INT(200, out.value);
        TEST_ASSERT_EQUAL_INT(7, (int)out.depth);
        TEST_ASSERT_EQUAL_UINT8((uint8_t)ZUG_TT_FLAG_LOWER, out.flag);
    }

    /* A shallower store of the colliding hash does NOT displace the
     * fresh deeper entry. */
    zug_tt_store(&tt, h, ZUG_MOVE_NONE, 300, 3, ZUG_TT_FLAG_UPPER);
    {
        ZugTTEntry out;

        TEST_ASSERT_FALSE(zug_tt_probe(&tt, h, &out));
        TEST_ASSERT_TRUE(zug_tt_probe(&tt, h + TABLE_16, &out));
        TEST_ASSERT_EQUAL_UINT64(h + TABLE_16, out.key);
        TEST_ASSERT_EQUAL_INT(200, out.value);
        TEST_ASSERT_EQUAL_INT(7, (int)out.depth);
    }
}

/* ---- depth preference ---- */

static void test_depth_preference(void)
{
    const uint64_t h = 5;
    ZugTranspositionTable tt;

    zug_tt_init(&tt, g_entries_16, TABLE_16);

    zug_tt_store(&tt, h, sample_move_a(), 10, 1, ZUG_TT_FLAG_EXACT);
    /* Deeper same-key store replaces. */
    zug_tt_store(&tt, h, sample_move_b(), 30, 3, ZUG_TT_FLAG_LOWER);
    {
        ZugTTEntry out;

        TEST_ASSERT_TRUE(zug_tt_probe(&tt, h, &out));
        TEST_ASSERT_EQUAL_INT(30, out.value);
        TEST_ASSERT_EQUAL_INT(3, (int)out.depth);
        TEST_ASSERT_EQUAL_UINT8((uint8_t)ZUG_TT_FLAG_LOWER, out.flag);
    }
    /* Shallower same-key store leaves the entry untouched. */
    zug_tt_store(&tt, h, sample_move_a(), 20, 2, ZUG_TT_FLAG_UPPER);
    {
        ZugTTEntry out;

        TEST_ASSERT_TRUE(zug_tt_probe(&tt, h, &out));
        TEST_ASSERT_EQUAL_INT(30, out.value);
        TEST_ASSERT_EQUAL_INT(3, (int)out.depth);
    }
    /* Equal depth replaces. */
    zug_tt_store(&tt, h, ZUG_MOVE_NONE, 33, 3, ZUG_TT_FLAG_EXACT);
    {
        ZugTTEntry out;

        TEST_ASSERT_TRUE(zug_tt_probe(&tt, h, &out));
        TEST_ASSERT_EQUAL_UINT64(h, out.key);
        TEST_ASSERT_EQUAL_UINT32((uint32_t)ZUG_MOVE_NONE, (uint32_t)out.move);
        TEST_ASSERT_EQUAL_INT(33, out.value);
        TEST_ASSERT_EQUAL_INT(3, (int)out.depth);
        TEST_ASSERT_EQUAL_UINT8((uint8_t)ZUG_TT_FLAG_EXACT, out.flag);
    }
}

/* ---- same-position refresh ---- */

static void test_same_key_refresh(void)
{
    const uint64_t h = 9;
    ZugTranspositionTable tt;

    zug_tt_init(&tt, g_entries_16, TABLE_16);
    zug_tt_store(&tt, h, sample_move_a(), 100, 4, ZUG_TT_FLAG_EXACT);

    /* Deeper store updates move/value/flag. */
    zug_tt_store(&tt, h, sample_move_b(), 200, 6, ZUG_TT_FLAG_LOWER);
    {
        ZugTTEntry out;

        TEST_ASSERT_TRUE(zug_tt_probe(&tt, h, &out));
        TEST_ASSERT_EQUAL_UINT32((uint32_t)sample_move_b(), (uint32_t)out.move);
        TEST_ASSERT_EQUAL_INT(200, out.value);
        TEST_ASSERT_EQUAL_INT(6, (int)out.depth);
        TEST_ASSERT_EQUAL_UINT8((uint8_t)ZUG_TT_FLAG_LOWER, out.flag);
    }

    /* Shallower store leaves the entry untouched. */
    zug_tt_store(&tt, h, ZUG_MOVE_NONE, 300, 5, ZUG_TT_FLAG_UPPER);
    {
        ZugTTEntry out;

        TEST_ASSERT_TRUE(zug_tt_probe(&tt, h, &out));
        TEST_ASSERT_EQUAL_INT(200, out.value);
        TEST_ASSERT_EQUAL_INT(6, (int)out.depth);
        TEST_ASSERT_EQUAL_UINT8((uint8_t)ZUG_TT_FLAG_LOWER, out.flag);
    }

    /* Equal depth replaces. */
    zug_tt_store(&tt, h, sample_move_a(), 400, 6, ZUG_TT_FLAG_EXACT);
    {
        ZugTTEntry out;

        TEST_ASSERT_TRUE(zug_tt_probe(&tt, h, &out));
        TEST_ASSERT_EQUAL_INT(400, out.value);
        TEST_ASSERT_EQUAL_UINT8((uint8_t)ZUG_TT_FLAG_EXACT, out.flag);
    }
}

/* ---- generation ---- */

static void test_generation(void)
{
    ZugTranspositionTable tt;

    zug_tt_init(&tt, g_entries_16, TABLE_16);
    /* Fill every slot with a deep entry at generation 0. */
    for (uint64_t i = 0; i < TABLE_16; ++i) {
        zug_tt_store(&tt, i, ZUG_MOVE_NONE, (int32_t)i, 9, ZUG_TT_FLAG_EXACT);
    }
    TEST_ASSERT_EQUAL_UINT64(TABLE_16, (uint64_t)zug_tt_used(&tt));

    zug_tt_new_generation(&tt);
    TEST_ASSERT_EQUAL_UINT8(1, tt.generation);

    /* Case 3: a SHALLOWER store of a colliding hash displaces the
     * stale deep entry. */
    zug_tt_store(&tt, 16, sample_move_a(), 500, 1, ZUG_TT_FLAG_UPPER);
    {
        ZugTTEntry out;

        TEST_ASSERT_TRUE(zug_tt_probe(&tt, 16, &out));
        TEST_ASSERT_EQUAL_UINT64(16, out.key);
        TEST_ASSERT_EQUAL_INT(500, out.value);
        TEST_ASSERT_EQUAL_INT(1, (int)out.depth);
        TEST_ASSERT_EQUAL_UINT8(1, out.generation);
        TEST_ASSERT_FALSE(zug_tt_probe(&tt, 0, &out));
    }

    /* Case 4: within the fresh generation the depth rule still
     * governs — a depth-0 collision does not displace depth-1. */
    zug_tt_store(&tt, 32, ZUG_MOVE_NONE, 600, 0, ZUG_TT_FLAG_EXACT);
    {
        ZugTTEntry out;

        TEST_ASSERT_FALSE(zug_tt_probe(&tt, 32, &out));
        TEST_ASSERT_TRUE(zug_tt_probe(&tt, 16, &out));
        TEST_ASSERT_EQUAL_INT(500, out.value);
    }
    /* ...and a deeper collision does displace. */
    zug_tt_store(&tt, 48, ZUG_MOVE_NONE, 700, 2, ZUG_TT_FLAG_LOWER);
    {
        ZugTTEntry out;

        TEST_ASSERT_TRUE(zug_tt_probe(&tt, 48, &out));
        TEST_ASSERT_EQUAL_INT(700, out.value);
        TEST_ASSERT_FALSE(zug_tt_probe(&tt, 16, &out));
    }

    /* Case 2 before case 3: a same-key store on a stale entry follows
     * the depth gate; a depth-3 store does not displace the stale
     * depth-9 entry for hash 1 (slot 1). */
    zug_tt_store(&tt, 1, ZUG_MOVE_NONE, 800, 3, ZUG_TT_FLAG_EXACT);
    {
        ZugTTEntry out;

        TEST_ASSERT_TRUE(zug_tt_probe(&tt, 1, &out));
        TEST_ASSERT_EQUAL_INT(1, (int)out.value); /* untouched: value 1 */
        TEST_ASSERT_EQUAL_INT(9, (int)out.depth);
        TEST_ASSERT_EQUAL_UINT8(0, out.generation);
    }
    /* A deeper same-key store on the stale entry replaces. */
    zug_tt_store(&tt, 1, sample_move_b(), 810, 10, ZUG_TT_FLAG_EXACT);
    {
        ZugTTEntry out;

        TEST_ASSERT_TRUE(zug_tt_probe(&tt, 1, &out));
        TEST_ASSERT_EQUAL_INT(810, out.value);
        TEST_ASSERT_EQUAL_INT(10, (int)out.depth);
        TEST_ASSERT_EQUAL_UINT8(1, out.generation);
    }
}

/* ---- clear ---- */

static void test_clear(void)
{
    ZugTranspositionTable tt;
    uint8_t generation_before;

    zug_tt_init(&tt, g_entries_16, TABLE_16);
    for (uint64_t i = 0; i < 10; ++i) {
        zug_tt_store(&tt, i, sample_move_a(), (int32_t)i, 2, ZUG_TT_FLAG_EXACT);
    }
    zug_tt_new_generation(&tt);
    generation_before = tt.generation;
    TEST_ASSERT_GREATER_THAN_UINT64(0, (uint64_t)zug_tt_used(&tt));

    zug_tt_clear(&tt);

    TEST_ASSERT_EQUAL_UINT64(0, (uint64_t)zug_tt_used(&tt));
    for (uint64_t i = 0; i < 10; ++i) {
        ZugTTEntry out;

        TEST_ASSERT_FALSE(zug_tt_probe(&tt, i, &out));
    }
    /* The generation survives a clear. */
    TEST_ASSERT_EQUAL_UINT8(generation_before, tt.generation);
}

/* ---- used counter ---- */

static void test_used_counter(void)
{
    ZugTranspositionTable tt;

    zug_tt_init(&tt, g_entries_1024, TABLE_1024);

    /* Distinct low bits, no collisions: hashes 0..N-1. */
    for (uint64_t i = 0; i < 1000; ++i) {
        zug_tt_store(&tt, i, ZUG_MOVE_NONE, (int32_t)i, 1, ZUG_TT_FLAG_EXACT);
    }
    TEST_ASSERT_EQUAL_UINT64(1000, (uint64_t)zug_tt_used(&tt));

    /* Re-storing the same key does not add a second entry. */
    zug_tt_store(&tt, 0, ZUG_MOVE_NONE, 5000, 9, ZUG_TT_FLAG_LOWER);
    TEST_ASSERT_EQUAL_UINT64(1000, (uint64_t)zug_tt_used(&tt));

    /* A collision displaces rather than adding (hash 1024 shares slot
     * 0; depth 9 >= the refreshed depth 9... first refresh depth is 9,
     * so a depth-10 store replaces). */
    zug_tt_store(&tt, 1024, ZUG_MOVE_NONE, 6000, 10, ZUG_TT_FLAG_UPPER);
    TEST_ASSERT_EQUAL_UINT64(1000, (uint64_t)zug_tt_used(&tt));
    {
        ZugTTEntry out;

        TEST_ASSERT_TRUE(zug_tt_probe(&tt, 1024, &out));
        TEST_ASSERT_EQUAL_UINT64(1024, out.key);
        TEST_ASSERT_FALSE(zug_tt_probe(&tt, 0, &out));
    }
}

/* ---- one-entry table (mask == 0) ---- */

static void test_single_entry_table(void)
{
    static ZugTTPackedEntry entries[1];
    ZugTranspositionTable tt;

    zug_tt_init(&tt, entries, 1);
    TEST_ASSERT_EQUAL_UINT64(0, (uint64_t)tt.mask);

    zug_tt_store(&tt, 0x1111, sample_move_a(), 10, 1, ZUG_TT_FLAG_EXACT);
    TEST_ASSERT_EQUAL_UINT64(1, (uint64_t)zug_tt_used(&tt));
    /* A deeper colliding hash displaces the only slot. */
    zug_tt_store(&tt, 0x2222, sample_move_b(), 20, 2, ZUG_TT_FLAG_LOWER);
    {
        ZugTTEntry out;

        TEST_ASSERT_TRUE(zug_tt_probe(&tt, 0x2222, &out));
        TEST_ASSERT_EQUAL_INT(20, out.value);
        TEST_ASSERT_FALSE(zug_tt_probe(&tt, 0x1111, &out));
    }
    TEST_ASSERT_EQUAL_UINT64(1, (uint64_t)zug_tt_used(&tt));
}
/* ---- perft-style walk (the integration invariant) ---- */

static int32_t walk_value(uint64_t hash)
{
    return (int32_t)(hash ^ (hash >> 32));
}

/* Store every node of the legal tree (root included). The node's
 * legal move list is generated exactly once here and reused both for
 * the store and for the descent. Recursion is deliberate and bounded
 * by depth (same pattern as perft.c and test_hash.c). */
// NOLINTNEXTLINE(misc-no-recursion)
static void walk_store_pass(ZugTranspositionTable *tt, ZugPosition *pos,
                            int depth)
{
    ZugMove moves[ZUG_MOVE_LIST_MAX];
    size_t count = zug_move_gen_legal(pos, moves, ZUG_MOVE_LIST_MAX);

    zug_tt_store(tt, pos->hash, count > 0 ? moves[0] : ZUG_MOVE_NONE,
                 walk_value(pos->hash), (int16_t)depth, ZUG_TT_FLAG_EXACT);
    if (depth <= 0) {
        return;
    }
    for (size_t i = 0; i < count; ++i) {
        ZugUndo undo;

        zug_position_make(pos, moves[i], &undo);
        TEST_ASSERT_EQUAL_UINT64(zug_position_hash(pos), pos->hash);
        TEST_ASSERT_TRUE(zug_position_is_valid(pos));
        walk_store_pass(tt, pos, depth - 1);
        zug_position_unmake(pos, moves[i], &undo);
        TEST_ASSERT_EQUAL_UINT64(zug_position_hash(pos), pos->hash);
    }
}

/* Re-walk the same tree and probe every node. Every hit must be
 * genuine: the entry's key is this position's hash and its value
 * derives from it (no corrupted or mis-keyed entries). */
// NOLINTNEXTLINE(misc-no-recursion)
static void walk_probe_pass(ZugTranspositionTable *tt, ZugPosition *pos,
                            int depth, size_t *hits)
{
    ZugMove moves[ZUG_MOVE_LIST_MAX];
    size_t count = zug_move_gen_legal(pos, moves, ZUG_MOVE_LIST_MAX);

    {
        ZugTTEntry out;

        if (zug_tt_probe(tt, pos->hash, &out)) {
            ++*hits;
            TEST_ASSERT_EQUAL_UINT64(pos->hash, out.key);
            TEST_ASSERT_EQUAL_INT(walk_value(pos->hash), out.value);
        }
    }
    if (depth <= 0) {
        return;
    }
    for (size_t i = 0; i < count; ++i) {
        ZugUndo undo;

        zug_position_make(pos, moves[i], &undo);
        TEST_ASSERT_EQUAL_UINT64(zug_position_hash(pos), pos->hash);
        TEST_ASSERT_TRUE(zug_position_is_valid(pos));
        walk_probe_pass(tt, pos, depth - 1, hits);
        zug_position_unmake(pos, moves[i], &undo);
        TEST_ASSERT_EQUAL_UINT64(zug_position_hash(pos), pos->hash);
    }
}

/* Store every node of the legal tree, then re-walk and probe every
 * node. All hits must be genuine (correct key and value), the
 * incremental hash invariant must hold at every node, and the table
 * must never overflow its caller-owned storage. */
static void test_perft_style_walk(void)
{
    static const struct {
        const char *fen;
        int depth;
    } walks[] = {
        {START_FEN, 3},
        {KIWIPETE_FEN, 2},
    };

    for (size_t w = 0; w < COUNT_OF(walks); ++w) {
        ZugPosition pos;
        ZugTranspositionTable tt;
        size_t hits = 0;

        zug_tt_init(&tt, g_entries_walk, WALK_ENTRIES);
        load_fen(walks[w].fen, &pos);
        TEST_ASSERT_EQUAL_UINT64(zug_position_hash(&pos), pos.hash);

        walk_store_pass(&tt, &pos, walks[w].depth);
        TEST_ASSERT_LESS_OR_EQUAL_UINT64((uint64_t)WALK_ENTRIES,
                                         (uint64_t)zug_tt_used(&tt));
        TEST_ASSERT_EQUAL_UINT64(zug_position_hash(&pos), pos.hash);

        walk_probe_pass(&tt, &pos, walks[w].depth, &hits);
        TEST_ASSERT_GREATER_THAN_UINT64(0, (uint64_t)hits);
        TEST_ASSERT_EQUAL_UINT64(zug_position_hash(&pos), pos.hash);

        printf("walk %s depth %d: hits=%zu used=%zu\n", walks[w].fen,
               walks[w].depth, hits, zug_tt_used(&tt));
    }
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_init_and_miss);
    RUN_TEST(test_round_trip);
    RUN_TEST(test_table_determinism);
    RUN_TEST(test_collision_behavior);
    RUN_TEST(test_depth_preference);
    RUN_TEST(test_same_key_refresh);
    RUN_TEST(test_generation);
    RUN_TEST(test_clear);
    RUN_TEST(test_used_counter);
    RUN_TEST(test_single_entry_table);
    RUN_TEST(test_perft_style_walk);
    return UNITY_END();
}
