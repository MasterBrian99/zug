#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "unity.h"
#include "zug/fen.h"
#include "zug/hash.h"
#include "zug/move.h"
#include "zug/position.h"
#include "zug/repetition.h"
#include "zug/types.h"

#define COUNT_OF(array) (sizeof(array) / sizeof((array)[0]))

#define START_FEN "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"

void setUp(void) {}

void tearDown(void) {}

static void load_startpos(ZugPosition *pos)
{
    ZugFenError error = ZUG_FEN_OK;

    TEST_ASSERT_TRUE(zug_fen_parse(START_FEN, pos, &error));
    TEST_ASSERT_EQUAL_INT(ZUG_FEN_OK, error);
}

static bool parse_move(const char *text, const ZugPosition *pos, ZugMove *move)
{
    ZugMoveParseError error = ZUG_MOVE_PARSE_OK;

    return zug_move_parse(text, pos, move, &error);
}

/* ---- init/push/pop/occurrences basics ---- */

static void test_init_push_pop_occurrences(void)
{
    ZugHistory history;

    zug_history_init(&history, 0x1111);
    TEST_ASSERT_EQUAL_UINT64(1, (uint64_t)history.count);
    TEST_ASSERT_EQUAL_UINT64(
        1, (uint64_t)zug_history_occurrences(&history, 0x1111));
    TEST_ASSERT_EQUAL_UINT64(
        0, (uint64_t)zug_history_occurrences(&history, 0x2222));

    TEST_ASSERT_TRUE(zug_history_push(&history, 0x2222));
    TEST_ASSERT_TRUE(zug_history_push(&history, 0x3333));
    TEST_ASSERT_TRUE(zug_history_push(&history, 0x1111));
    TEST_ASSERT_EQUAL_UINT64(4, (uint64_t)history.count);
    TEST_ASSERT_EQUAL_UINT64(
        2, (uint64_t)zug_history_occurrences(&history, 0x1111));
    TEST_ASSERT_EQUAL_UINT64(
        1, (uint64_t)zug_history_occurrences(&history, 0x2222));
    TEST_ASSERT_EQUAL_UINT64(
        1, (uint64_t)zug_history_occurrences(&history, 0x3333));
    TEST_ASSERT_EQUAL_UINT64(
        0, (uint64_t)zug_history_occurrences(&history, 0x4444));

    zug_history_pop(&history);
    TEST_ASSERT_EQUAL_UINT64(3, (uint64_t)history.count);
    TEST_ASSERT_EQUAL_UINT64(
        1, (uint64_t)zug_history_occurrences(&history, 0x1111));

    zug_history_pop(&history);
    zug_history_pop(&history);
    TEST_ASSERT_EQUAL_UINT64(1, (uint64_t)history.count);
    TEST_ASSERT_EQUAL_UINT64(
        1, (uint64_t)zug_history_occurrences(&history, 0x1111));

    TEST_ASSERT_TRUE(zug_history_push(&history, 0x1111));
    TEST_ASSERT_EQUAL_UINT64(
        2, (uint64_t)zug_history_occurrences(&history, 0x1111));
}

/* ---- full-to-capacity behavior ---- */

static void test_capacity_limit(void)
{
    ZugHistory history;

    zug_history_init(&history, 1);
    for (uint64_t i = 2; i <= (uint64_t)ZUG_HISTORY_MAX; ++i) {
        TEST_ASSERT_TRUE(zug_history_push(&history, i));
    }
    TEST_ASSERT_EQUAL_UINT64((uint64_t)ZUG_HISTORY_MAX,
                             (uint64_t)history.count);

    TEST_ASSERT_FALSE(zug_history_push(&history, ZUG_HISTORY_MAX + 1));
    TEST_ASSERT_EQUAL_UINT64((uint64_t)ZUG_HISTORY_MAX,
                             (uint64_t)history.count);

    zug_history_pop(&history);
    TEST_ASSERT_TRUE(zug_history_push(&history, ZUG_HISTORY_MAX + 1));
    TEST_ASSERT_EQUAL_UINT64((uint64_t)ZUG_HISTORY_MAX,
                             (uint64_t)history.count);
}

/* ---- threefold repetition over a real line ---- */

/* Play the knight shuffle g1f3 g8f6 f3g1 f6g8 twice from startpos. The
 * position after each full cycle is exactly startpos (knight moves
 * change neither the side to move, nor castling rights, nor the en
 * passant square), so the startpos hash occurs three times only after
 * the eighth move. */
static void test_knight_shuffle_threefold(void)
{
    static const char *const shuffle[8] = {
        "g1f3", "g8f6", "f3g1", "f6g8", "g1f3", "g8f6", "f3g1", "f6g8",
    };
    ZugPosition pos;
    ZugHistory history;
    uint64_t startpos_hash;

    load_startpos(&pos);
    startpos_hash = zug_position_hash(&pos);
    zug_history_init(&history, startpos_hash);

    for (size_t i = 0; i < COUNT_OF(shuffle); ++i) {
        ZugMove move;
        uint64_t current_hash;

        TEST_ASSERT_TRUE(parse_move(shuffle[i], &pos, &move));
        {
            ZugUndo undo;

            zug_position_make(&pos, move, &undo);
        }
        current_hash = zug_position_hash(&pos);
        TEST_ASSERT_TRUE(zug_history_push(&history, current_hash));

        TEST_ASSERT_EQUAL_UINT64_MESSAGE(
            current_hash, history.hashes[history.count - 1], shuffle[i]);
        if (i + 1 < COUNT_OF(shuffle)) {
            /* No position has three occurrences before the eighth
             * move: even the startpos hash only reaches two after the
             * first cycle (move 4). */
            TEST_ASSERT_FALSE_MESSAGE(
                zug_is_repetition(&history, current_hash, 3), shuffle[i]);
        }
    }

    /* After the eighth move the position is startpos again: three
     * occurrences of the startpos hash, threefold detected. */
    TEST_ASSERT_EQUAL_UINT64(startpos_hash, zug_position_hash(&pos));
    TEST_ASSERT_EQUAL_UINT64(
        3, (uint64_t)zug_history_occurrences(&history, startpos_hash));
    TEST_ASSERT_TRUE(zug_is_repetition(&history, startpos_hash, 3));

    /* The repeated positions are genuinely identical in every field
     * the hash covers (side to move, castling rights, en passant). */
    TEST_ASSERT_EQUAL_INT((int)ZUG_WHITE, (int)pos.side_to_move);
    TEST_ASSERT_EQUAL_UINT8((uint8_t)ZUG_CASTLING_ALL, pos.castling_rights);
    TEST_ASSERT_EQUAL_INT((int)ZUG_SQUARE_NONE, (int)pos.en_passant_square);
}

/* After the first cycle (four moves) the startpos hash has two
 * occurrences: two-fold yes, threefold no. */
static void test_threshold_two_vs_three(void)
{
    static const char *const shuffle[4] = {"g1f3", "g8f6", "f3g1", "f6g8"};
    ZugPosition pos;
    ZugHistory history;
    uint64_t startpos_hash;

    load_startpos(&pos);
    startpos_hash = zug_position_hash(&pos);
    zug_history_init(&history, startpos_hash);

    for (size_t i = 0; i < COUNT_OF(shuffle); ++i) {
        ZugMove move;

        TEST_ASSERT_TRUE(parse_move(shuffle[i], &pos, &move));
        {
            ZugUndo undo;

            zug_position_make(&pos, move, &undo);
        }
        TEST_ASSERT_TRUE(zug_history_push(&history, zug_position_hash(&pos)));
    }

    TEST_ASSERT_EQUAL_UINT64(
        2, (uint64_t)zug_history_occurrences(&history, startpos_hash));
    TEST_ASSERT_TRUE(zug_is_repetition(&history, startpos_hash, 1));
    TEST_ASSERT_TRUE(zug_is_repetition(&history, startpos_hash, 2));
    TEST_ASSERT_FALSE(zug_is_repetition(&history, startpos_hash, 3));

    /* The once-occurring middle positions do not even reach two. */
    TEST_ASSERT_FALSE(zug_is_repetition(&history, history.hashes[1], 2));
}

/* ---- non-repeating line ---- */

/* A few distinct developing moves produce no repetition at all. */
static void test_non_repeating_line(void)
{
    static const char *const line[5] = {
        "e2e4", "d7d5", "g1f3", "b8c6", "f1b5",
    };
    ZugPosition pos;
    ZugHistory history;

    load_startpos(&pos);
    zug_history_init(&history, zug_position_hash(&pos));

    for (size_t i = 0; i < COUNT_OF(line); ++i) {
        ZugMove move;
        uint64_t current_hash;

        TEST_ASSERT_TRUE(parse_move(line[i], &pos, &move));
        {
            ZugUndo undo;

            zug_position_make(&pos, move, &undo);
        }
        current_hash = zug_position_hash(&pos);
        TEST_ASSERT_TRUE(zug_history_push(&history, current_hash));

        TEST_ASSERT_EQUAL_UINT64_MESSAGE(
            1, (uint64_t)zug_history_occurrences(&history, current_hash),
            line[i]);
        TEST_ASSERT_FALSE(zug_is_repetition(&history, current_hash, 2));
        TEST_ASSERT_FALSE(zug_is_repetition(&history, current_hash, 3));
    }
}

/* ---- indexed-history collision stress ----
 *
 * Every key in `keys` maps to index slot 0 (key & 2047 == 0), so at
 * most one of them can be indexed at a time; the others are answered
 * by the exact linear-scan fallback. After EVERY push and pop, every
 * query key's occurrence count must equal an independent brute-force
 * recount of hashes[0..count) — proving the index is a cache, never
 * an approximation. Pop order is the exact LIFO reverse of push
 * order (the stack contract). */

static size_t brute_force_occurrences(const ZugHistory *history, uint64_t hash)
{
    size_t occurrences = 0;

    for (size_t i = 0; i < history->count; ++i) {
        if (history->hashes[i] == hash) {
            ++occurrences;
        }
    }
    return occurrences;
}

static void test_collision_stress(void)
{
    /* All share slot 0: 0, 2048, 4096, 6144, 8192. 1 is a bystander
     * (own slot); 9999 never occurs. */
    static const uint64_t keys[] = {
        2048, 0, 4096, 0,    2048, 6144, 1, 4096, 0, 2048,
        8192, 1, 2048, 6144, 4096, 0,    1, 2048, 0, 4096,
    };
    static const uint64_t queries[] = {0, 2048, 4096, 6144, 8192, 1, 9999};
    ZugHistory history;

    zug_history_init(&history, 2048); /* the root claims slot 0 */

    for (size_t i = 0; i < COUNT_OF(keys); ++i) {
        TEST_ASSERT_TRUE(zug_history_push(&history, keys[i]));
        for (size_t q = 0; q < COUNT_OF(queries); ++q) {
            TEST_ASSERT_EQUAL_UINT64_MESSAGE(
                (uint64_t)brute_force_occurrences(&history, queries[q]),
                (uint64_t)zug_history_occurrences(&history, queries[q]),
                "push");
        }
    }
    for (size_t i = COUNT_OF(keys); i > 0; --i) {
        zug_history_pop(&history);
        for (size_t q = 0; q < COUNT_OF(queries); ++q) {
            TEST_ASSERT_EQUAL_UINT64_MESSAGE(
                (uint64_t)brute_force_occurrences(&history, queries[q]),
                (uint64_t)zug_history_occurrences(&history, queries[q]), "pop");
        }
    }
    TEST_ASSERT_EQUAL_UINT64(1, (uint64_t)history.count);
    TEST_ASSERT_EQUAL_UINT64(1,
                             (uint64_t)zug_history_occurrences(&history, 2048));
}

/* A collided (unindexed) key's count is exact: 0x100 and 0x900 share
 * index slot 256 (0x100 & 2047 == 0x900 & 2047 == 256), so with the
 * root on 0x100, 0x900 is never indexed and every count comes from
 * the exact linear-scan fallback, while 0x100's count comes from the
 * index. Both must agree with the true stack contents through a full
 * LIFO pop cycle. */
static void test_fallback_exactness(void)
{
    ZugHistory history;

    TEST_ASSERT_EQUAL_UINT64(
        (uint64_t)(0x100u & (ZUG_HISTORY_INDEX_SLOTS - 1)),
        (uint64_t)(0x900u & (ZUG_HISTORY_INDEX_SLOTS - 1)));

    zug_history_init(&history, 0x100);
    TEST_ASSERT_TRUE(zug_history_push(&history, 0x900));
    TEST_ASSERT_TRUE(zug_history_push(&history, 0x100));
    TEST_ASSERT_TRUE(zug_history_push(&history, 0x900));
    TEST_ASSERT_TRUE(zug_history_push(&history, 0x900));

    TEST_ASSERT_EQUAL_UINT64(
        3, (uint64_t)zug_history_occurrences(&history, 0x900));
    TEST_ASSERT_EQUAL_UINT64(
        2, (uint64_t)zug_history_occurrences(&history, 0x100));

    zug_history_pop(&history); /* 0x900 */
    TEST_ASSERT_EQUAL_UINT64(
        2, (uint64_t)zug_history_occurrences(&history, 0x900));
    zug_history_pop(&history); /* 0x900 */
    TEST_ASSERT_EQUAL_UINT64(
        1, (uint64_t)zug_history_occurrences(&history, 0x900));
    zug_history_pop(&history); /* 0x100 */
    TEST_ASSERT_EQUAL_UINT64(
        1, (uint64_t)zug_history_occurrences(&history, 0x900));
    TEST_ASSERT_EQUAL_UINT64(
        1, (uint64_t)zug_history_occurrences(&history, 0x100));
    zug_history_pop(&history); /* 0x900 */
    TEST_ASSERT_EQUAL_UINT64(
        0, (uint64_t)zug_history_occurrences(&history, 0x900));
    TEST_ASSERT_EQUAL_UINT64(
        1, (uint64_t)zug_history_occurrences(&history, 0x100));
    zug_history_pop(&history); /* the root */
    TEST_ASSERT_EQUAL_UINT64(
        0, (uint64_t)zug_history_occurrences(&history, 0x100));
    TEST_ASSERT_EQUAL_UINT64(0, (uint64_t)history.count);
}

/* Re-initializing a used history must clear the whole occurrence
 * index (including stale counts of keys whose slots are elsewhere)
 * and claim the new root's slot. */
static void test_init_clears_stale_index(void)
{
    ZugHistory history;

    zug_history_init(&history, 0x100);
    TEST_ASSERT_TRUE(zug_history_push(&history, 0x100));
    TEST_ASSERT_TRUE(zug_history_push(&history, 0x100));
    TEST_ASSERT_EQUAL_UINT64(
        3, (uint64_t)zug_history_occurrences(&history, 0x100));

    zug_history_init(&history, 0x200);
    TEST_ASSERT_EQUAL_UINT64(1, (uint64_t)history.count);
    TEST_ASSERT_EQUAL_UINT64(
        1, (uint64_t)zug_history_occurrences(&history, 0x200));
    TEST_ASSERT_EQUAL_UINT64(
        0, (uint64_t)zug_history_occurrences(&history, 0x100));
    TEST_ASSERT_EQUAL_UINT64(
        0, (uint64_t)zug_history_occurrences(&history, 0x900));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_init_push_pop_occurrences);
    RUN_TEST(test_capacity_limit);
    RUN_TEST(test_knight_shuffle_threefold);
    RUN_TEST(test_threshold_two_vs_three);
    RUN_TEST(test_non_repeating_line);
    RUN_TEST(test_collision_stress);
    RUN_TEST(test_fallback_exactness);
    RUN_TEST(test_init_clears_stale_index);
    return UNITY_END();
}
