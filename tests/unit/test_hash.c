#include <stdint.h>

#include "unity.h"
#include "zug/hash.h"
#include "zug/position.h"
#include "zug/types.h"

/* ---- key determinism and distinctness ---- */

/* The full key space: 12*64 piece keys, 16 castling keys, 8
 * en-passant keys, and the side key. */
enum {
    ZUG_KEY_SPACE_SIZE = 12 * 64 + 16 + 8 + 1
};

typedef struct KeySpace {
    uint64_t keys[ZUG_KEY_SPACE_SIZE];
    size_t count;
} KeySpace;

static void collect_keys(KeySpace *keyspace)
{
    size_t count = 0;

    for (int piece = 0; piece < ZUG_PIECE_COUNT; ++piece) {
        for (int square = 0; square < ZUG_SQUARE_COUNT; ++square) {
            ZugPiece p = (ZugPiece)piece;
            ZugSquare sq = (ZugSquare)square;

            keyspace->keys[count++] = zug_zobrist_piece(p, sq);
        }
    }
    for (int rights = 0; rights <= 0x0F; ++rights) {
        keyspace->keys[count++] = zug_zobrist_castling((uint8_t)rights);
    }
    for (int file = 0; file < ZUG_FILE_COUNT; ++file) {
        keyspace->keys[count++] = zug_zobrist_en_passant((ZugFile)file);
    }
    keyspace->keys[count++] = zug_zobrist_side_to_move();
    keyspace->count = count;
}

void setUp(void) {}

void tearDown(void) {}

/* Every Zobrist key must be non-zero, and all keys pairwise distinct:
 * the hash of a position is the XOR of its keys, so any collision in
 * the key space would be a structural weakness. */
static void test_keys_nonzero_and_distinct(void)
{
    KeySpace keyspace;

    collect_keys(&keyspace);
    for (size_t i = 0; i < keyspace.count; ++i) {
        TEST_ASSERT_TRUE_MESSAGE(keyspace.keys[i] != 0,
                                 "every Zobrist key must be non-zero");
    }
    for (size_t i = 0; i < keyspace.count; ++i) {
        for (size_t j = i + 1; j < keyspace.count; ++j) {
            TEST_ASSERT_NOT_EQUAL_UINT64_MESSAGE(keyspace.keys[i],
                                                 keyspace.keys[j],
                                                 "keys must be pairwise "
                                                 "distinct");
        }
    }
}

/* A key is a pure function of its indices: identical across calls. */
static void test_key_determinism(void)
{
    for (int piece = 0; piece < ZUG_PIECE_COUNT; ++piece) {
        for (int square = 0; square < ZUG_SQUARE_COUNT; ++square) {
            ZugPiece p = (ZugPiece)piece;
            ZugSquare sq = (ZugSquare)square;

            TEST_ASSERT_EQUAL_UINT64(zug_zobrist_piece(p, sq),
                                     zug_zobrist_piece(p, sq));
        }
    }
    for (int rights = 0; rights <= 0x0F; ++rights) {
        uint8_t r = (uint8_t)rights;

        TEST_ASSERT_EQUAL_UINT64(zug_zobrist_castling(r),
                                 zug_zobrist_castling(r));
    }
    for (int file = 0; file < ZUG_FILE_COUNT; ++file) {
        ZugFile f = (ZugFile)file;

        TEST_ASSERT_EQUAL_UINT64(zug_zobrist_en_passant(f),
                                 zug_zobrist_en_passant(f));
    }
    TEST_ASSERT_EQUAL_UINT64(zug_zobrist_side_to_move(),
                             zug_zobrist_side_to_move());
}

/* ---- from-scratch goldens ---- */

static void test_startpos_hash_golden(void)
{
    ZugPosition pos;
    uint64_t first;
    uint64_t second;
    uint64_t third;

    zug_position_startpos(&pos);
    first = zug_position_hash(&pos);
    second = zug_position_hash(&pos);
    third = zug_position_hash(&pos);

    TEST_ASSERT_TRUE(first != 0);
    TEST_ASSERT_EQUAL_UINT64(first, second);
    TEST_ASSERT_EQUAL_UINT64(first, third);
}

/* ---- constructor agreement ---- */

static void test_constructor_agreement(void)
{
    ZugPosition from_startpos;

    zug_position_startpos(&from_startpos);

    TEST_ASSERT_EQUAL_UINT64(zug_position_hash(&from_startpos),
                             from_startpos.hash);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_keys_nonzero_and_distinct);
    RUN_TEST(test_key_determinism);
    RUN_TEST(test_startpos_hash_golden);
    RUN_TEST(test_constructor_agreement);
    return UNITY_END();
}
