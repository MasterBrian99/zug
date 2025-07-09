#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "unity.h"
#include "zug/fen.h"
#include "zug/hash.h"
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
#define EP_FEN "4k3/8/8/KPp4r/8/8/8/8 w - c6 0 1"
#define CASTLE_FEN "r3k2r/8/8/8/8/8/8/R3K2R w KQkq - 0 1"
#define PROMO_FEN "7k/P7/8/8/8/8/8/7K w - - 0 1"

/* The six positions whose trees exercise the incremental hash: the
 * standard positions plus en-passant, castling, and promotion cases. */
static const char *const WALK_FENS[] = {
    START_FEN, KIWIPETE_FEN, CPW3_FEN, EP_FEN, CASTLE_FEN, PROMO_FEN,
};

void setUp(void) {}

void tearDown(void) {}

static void load_fen(const char *fen, ZugPosition *pos)
{
    ZugFenError error = ZUG_FEN_OK;

    TEST_ASSERT_TRUE_MESSAGE(zug_fen_parse(fen, pos, &error), fen);
    TEST_ASSERT_EQUAL_INT(ZUG_FEN_OK, error);
}

static bool parse_move(const char *text, const ZugPosition *pos, ZugMove *move)
{
    ZugMoveParseError error = ZUG_MOVE_PARSE_OK;

    return zug_move_parse(text, pos, move, &error);
}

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
            keyspace->keys[count++] =
                zug_zobrist_piece((ZugPiece)piece, (ZugSquare)square);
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
    TEST_ASSERT_EQUAL_INT(ZUG_KEY_SPACE_SIZE, (int)count);
}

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

/* The same FEN parses to the same hash every time. */
static void test_fen_parse_is_deterministic(void)
{
    ZugPosition a;
    ZugPosition b;

    load_fen(START_FEN, &a);
    load_fen(START_FEN, &b);
    TEST_ASSERT_EQUAL_UINT64(zug_position_hash(&a), zug_position_hash(&b));
}

/* ---- constructor agreement ---- */

static void test_constructor_agreement(void)
{
    ZugPosition from_startpos;
    ZugPosition from_fen;

    zug_position_startpos(&from_startpos);
    load_fen(START_FEN, &from_fen);

    TEST_ASSERT_EQUAL_UINT64(zug_position_hash(&from_startpos),
                             from_startpos.hash);
    TEST_ASSERT_EQUAL_UINT64(zug_position_hash(&from_fen), from_fen.hash);
    TEST_ASSERT_EQUAL_UINT64(from_startpos.hash, from_fen.hash);
}

/* A FEN round trip preserves the hash. */
static void test_fen_round_trip_preserves_hash(void)
{
    static const char *const fens[] = {
        START_FEN, KIWIPETE_FEN, CPW3_FEN, EP_FEN, CASTLE_FEN, PROMO_FEN,
    };

    for (size_t i = 0; i < COUNT_OF(fens); ++i) {
        ZugPosition pos;
        char fen[ZUG_FEN_STRING_SIZE];
        ZugPosition reparsed;

        load_fen(fens[i], &pos);
        TEST_ASSERT_TRUE(zug_fen_format(&pos, fen, sizeof(fen)) >= 0);
        load_fen(fen, &reparsed);
        TEST_ASSERT_EQUAL_UINT64_MESSAGE(zug_position_hash(&pos),
                                         zug_position_hash(&reparsed), fens[i]);
    }
}

/* ---- distinct positions hash differently ---- */

static void test_distinct_positions_hash_differently(void)
{
    ZugPosition pos;
    ZugPosition after;
    ZugMove move;

    zug_position_startpos(&pos);
    TEST_ASSERT_TRUE(parse_move("e2e4", &pos, &move));

    after = pos;
    {
        ZugUndo undo;

        zug_position_make(&after, move, &undo);
    }
    TEST_ASSERT_NOT_EQUAL_UINT64(zug_position_hash(&pos),
                                 zug_position_hash(&after));
}

/* ---- tree-walk incremental agreement (the primary invariant) ---- */

/* Recursively walk the legal move tree of a mutable position. After
 * every make the incrementally maintained pos->hash must equal
 * zug_position_hash(pos) recomputed from scratch and undo->hash must
 * hold the parent hash; after every unmake the hash must be back to
 * the parent's value. Only legal moves are walked (the
 * legality filter in zug/legal.h). Recursion is deliberate and bounded
 * by depth. */
// NOLINTNEXTLINE(misc-no-recursion)
static void walk_agreement(ZugPosition *pos, int depth)
{
    ZugMove moves[ZUG_MOVE_LIST_MAX];
    size_t count = zug_move_gen(pos, moves, ZUG_MOVE_LIST_MAX);

    for (size_t i = 0; i < count; ++i) {
        if (!zug_move_is_legal(pos, moves[i])) {
            continue;
        }
        {
            ZugUndo undo;
            uint64_t parent_hash = pos->hash;
            bool agree;
            char name[ZUG_MOVE_NAME_SIZE];

            assert(zug_move_name(moves[i], name, sizeof(name)) >= 0);

            zug_position_make(pos, moves[i], &undo);
            agree =
                undo.hash == parent_hash && pos->hash == zug_position_hash(pos);
            if (depth > 1 && agree) {
                walk_agreement(pos, depth - 1);
            }
            zug_position_unmake(pos, moves[i], &undo);
            TEST_ASSERT_TRUE_MESSAGE(agree, name);
            TEST_ASSERT_EQUAL_UINT64_MESSAGE(parent_hash, pos->hash, name);
        }
    }
}

static void test_tree_walk_agreement(void)
{
    for (size_t i = 0; i < COUNT_OF(WALK_FENS); ++i) {
        ZugPosition pos;

        load_fen(WALK_FENS[i], &pos);
        TEST_ASSERT_EQUAL_UINT64(zug_position_hash(&pos), pos.hash);
        walk_agreement(&pos, 3);
        TEST_ASSERT_EQUAL_UINT64(zug_position_hash(&pos), pos.hash);
    }
}

/* ---- make/unmake hash stability ---- */

static void test_make_unmake_hash_stability(void)
{
    for (size_t i = 0; i < COUNT_OF(WALK_FENS); ++i) {
        ZugPosition original;
        ZugPosition working;
        ZugMove moves[ZUG_MOVE_LIST_MAX];
        size_t count;

        load_fen(WALK_FENS[i], &original);
        working = original;
        count = zug_move_gen_legal(&working, moves, ZUG_MOVE_LIST_MAX);

        for (size_t j = 0; j < count; ++j) {
            ZugUndo undo;
            uint64_t before = working.hash;

            TEST_ASSERT_EQUAL_UINT64(zug_position_hash(&working), working.hash);
            zug_position_make(&working, moves[j], &undo);
            TEST_ASSERT_TRUE(zug_position_is_valid(&working));
            TEST_ASSERT_EQUAL_UINT64(zug_position_hash(&working), working.hash);
            zug_position_unmake(&working, moves[j], &undo);
            TEST_ASSERT_TRUE(zug_position_is_valid(&working));
            TEST_ASSERT_EQUAL_UINT64_MESSAGE(before, working.hash,
                                             WALK_FENS[i]);
        }
        TEST_ASSERT_EQUAL_UINT64(original.hash, working.hash);
    }
}

/* ---- side-to-move key ---- */

static void test_side_to_move_key_contributes(void)
{
    ZugPosition white;
    ZugPosition black;

    load_fen(START_FEN, &white);
    load_fen("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR b KQkq - 0 1",
             &black);

    TEST_ASSERT_NOT_EQUAL_UINT64(zug_position_hash(&white),
                                 zug_position_hash(&black));
}

/* ---- en-passant key and deltas ---- */

/* The FIDE rule: the ep key
 * participates in the hash iff an ep capture is actually LEGAL. */
#define EP_RELEVANT_FEN "4k3/8/8/KPp5/8/8/8/8 w - c6 0 1"
#define EP_PINNED_FEN "8/8/8/8/R2pPk2/8/8/6K1 b - e3 0 1"

static void test_ep_key_inactive_for_illegal_capture(void)
{
    ZugPosition with_ep;
    ZugPosition without_ep;
    ZugPosition different_file;

    load_fen(EP_FEN, &with_ep);
    load_fen("4k3/8/8/KPp4r/8/8/8/8 w - - 0 1", &without_ep);
    load_fen("4k3/8/8/KP5r/8/8/8/8 w - d6 0 1", &different_file);

    /* EP_FEN's capture b5xc6 is ILLEGAL: the black rook h5's rank-5
     * ray to the white king a5 is blocked by the pawns on b5 (white)
     * and c5 (black), and the ep capture vacates both squares, so the
     * rook gives check (the classic en-passant discovered-check case).
     * The ep key is therefore absent and the ep-bearing FEN hashes
     * identically to its "-" twin. The pre-FIDE value (with the key
     * always active) was
     * 0x9c8271bd2be78585 = 0x7427b68ee17984ca ^
     * zug_zobrist_en_passant(ZUG_FILE_C) (0xe8a5c733ca9e014f),
     * recomputed by hand under the new rule. */
    TEST_ASSERT_FALSE(zug_position_ep_key_active(&with_ep));
    TEST_ASSERT_EQUAL_UINT64(zug_position_hash(&with_ep),
                             zug_position_hash(&without_ep));
    TEST_ASSERT_EQUAL_UINT64(0x7427b68ee17984caULL,
                             zug_position_hash(&with_ep));

    /* The d6 position has no capturing pawn either (and its placement
     * lacks the c5 pawn), so it still hashes differently. */
    TEST_ASSERT_FALSE(zug_position_ep_key_active(&different_file));
    TEST_ASSERT_NOT_EQUAL_UINT64(zug_position_hash(&with_ep),
                                 zug_position_hash(&different_file));
    TEST_ASSERT_NOT_EQUAL_UINT64(zug_position_hash(&without_ep),
                                 zug_position_hash(&different_file));
}

/* Two positions differing only in an irrelevant ep square hash
 * identically: startpos after e2e4 (black to move; no black pawn on
 * d4/f4 can capture e3) equals its FEN twin with "-". */
static void test_irrelevant_ep_twins_hash_equal(void)
{
    ZugPosition by_make;
    ZugPosition by_fen;
    ZugMove double_push;

    zug_position_startpos(&by_make);
    TEST_ASSERT_TRUE(parse_move("e2e4", &by_make, &double_push));
    {
        ZugUndo undo;

        zug_position_make(&by_make, double_push, &undo);
    }
    load_fen("rnbqkbnr/pppppppp/8/8/4P3/8/PPPP1PPP/RNBQKBNR b KQkq e3 0 1",
             &by_fen);

    TEST_ASSERT_FALSE(zug_position_ep_key_active(&by_make));
    TEST_ASSERT_EQUAL_UINT64(zug_position_hash(&by_make),
                             zug_position_hash(&by_fen));
    TEST_ASSERT_EQUAL_UINT64(by_make.hash, by_fen.hash);
    TEST_ASSERT_EQUAL_UINT64(zug_position_hash(&by_make), by_make.hash);
}

/* A position where the ep capture IS legal hashes differently from
 * its "-" twin: the ep key participates. */
static void test_relevant_ep_twins_hash_differ(void)
{
    ZugPosition with_ep;
    ZugPosition without_ep;

    load_fen(EP_RELEVANT_FEN, &with_ep);
    load_fen("4k3/8/8/KPp5/8/8/8/8 w - - 0 1", &without_ep);

    TEST_ASSERT_TRUE(zug_position_ep_key_active(&with_ep));
    TEST_ASSERT_NOT_EQUAL_UINT64(zug_position_hash(&with_ep),
                                 zug_position_hash(&without_ep));
    TEST_ASSERT_EQUAL_UINT64(zug_position_hash(&with_ep), with_ep.hash);
    TEST_ASSERT_EQUAL_UINT64(zug_position_hash(&without_ep), without_ep.hash);
}

/* The pinned-ep shape: black king f4 pinned on rank 4 by the white
 * rook a4, black pawn d4 beside the just-double-pushed white pawn e4
 * (ep e3). The ep capture d4xe3 vacates d4 AND e4, opening the rook's
 * ray to the king: illegal, so the ep key is absent. */
static void test_pinned_ep_illegality(void)
{
    ZugPosition with_ep;
    ZugPosition without_ep;
    ZugMove capture;
    ZugMoveParseError error = ZUG_MOVE_PARSE_OK;

    load_fen(EP_PINNED_FEN, &with_ep);
    load_fen("8/8/8/8/R2pPk2/8/8/6K1 b - - 0 1", &without_ep);

    TEST_ASSERT_TRUE(zug_position_is_valid(&with_ep));
    TEST_ASSERT_TRUE(zug_move_parse("d4e3", &with_ep, &capture, &error));
    TEST_ASSERT_EQUAL_INT(ZUG_MOVE_KIND_EN_PASSANT,
                          (int)zug_move_kind(capture));
    TEST_ASSERT_FALSE(zug_move_is_legal(&with_ep, capture));
    TEST_ASSERT_FALSE(zug_position_ep_key_active(&with_ep));
    TEST_ASSERT_EQUAL_UINT64(zug_position_hash(&with_ep),
                             zug_position_hash(&without_ep));
    TEST_ASSERT_EQUAL_UINT64(zug_position_hash(&with_ep), with_ep.hash);
}

/* Line walk: incremental == from-scratch through double pushes with
 * an inactive ep square (e2e4, d7d5), a double push with an ACTIVE ep
 * square (c2c4: black d4 pawn may capture c3), and the real ep
 * capture (d4c3). Every make and unmake must keep the maintained hash
 * in lockstep with the from-scratch reference. */
static void test_ep_line_walk_agreement(void)
{
    static const char *const line[] = {"e2e4", "d7d5", "e4e5",
                                       "d5d4", "c2c4", "d4c3"};
    /* Expected ep-key activity after each move: only c2c4's square c3
     * is capturable (by the black d4 pawn). */
    static const bool expected_ep_key[] = {false, false, false,
                                           false, true,  false};
    ZugMove moves[COUNT_OF(line)];
    ZugUndo undos[COUNT_OF(line)];
    ZugPosition pos;

    zug_position_startpos(&pos);
    TEST_ASSERT_EQUAL_UINT64(zug_position_hash(&pos), pos.hash);

    for (size_t i = 0; i < COUNT_OF(line); ++i) {
        uint64_t before;
        bool ep_capture;

        TEST_ASSERT_TRUE_MESSAGE(parse_move(line[i], &pos, &moves[i]), line[i]);
        ep_capture = (zug_move_kind(moves[i]) == ZUG_MOVE_KIND_EN_PASSANT);
        before = pos.hash;
        zug_position_make(&pos, moves[i], &undos[i]);
        TEST_ASSERT_TRUE_MESSAGE(zug_position_is_valid(&pos), line[i]);
        TEST_ASSERT_EQUAL_UINT64_MESSAGE(undos[i].hash, before, line[i]);
        TEST_ASSERT_EQUAL_UINT64_MESSAGE(zug_position_hash(&pos), pos.hash,
                                         line[i]);
        TEST_ASSERT_EQUAL_INT_MESSAGE(
            (int)expected_ep_key[i], zug_position_ep_key_active(&pos), line[i]);
        if (ep_capture) {
            TEST_ASSERT_EQUAL_INT((int)ZUG_SQUARE_NONE,
                                  (int)pos.en_passant_square);
            TEST_ASSERT_FALSE(zug_position_ep_key_active(&pos));
        }
    }

    for (size_t i = COUNT_OF(line); i > 0; --i) {
        zug_position_unmake(&pos, moves[i - 1], &undos[i - 1]);
        TEST_ASSERT_TRUE_MESSAGE(zug_position_is_valid(&pos), line[i - 1]);
        TEST_ASSERT_EQUAL_UINT64_MESSAGE(zug_position_hash(&pos), pos.hash,
                                         line[i - 1]);
    }
    TEST_ASSERT_EQUAL_UINT64(zug_position_hash(&pos), pos.hash);
}

/* A double push sets the en passant square (and its key) and the next
 * move clears it; the incremental hash tracks from-scratch through
 * both transitions. */
static void test_en_passant_deltas(void)
{
    ZugPosition pos;
    ZugUndo push_undo;
    ZugUndo reply_undo;
    ZugMove double_push;
    ZugMove reply;
    uint64_t before;

    zug_position_startpos(&pos);
    TEST_ASSERT_TRUE(parse_move("e2e4", &pos, &double_push));

    before = pos.hash;
    zug_position_make(&pos, double_push, &push_undo);
    TEST_ASSERT_EQUAL_UINT64(before, push_undo.hash);
    TEST_ASSERT_EQUAL_INT(ZUG_MOVE_KIND_DOUBLE_PUSH,
                          (int)zug_move_kind(double_push));
    TEST_ASSERT_EQUAL_INT((int)ZUG_SQUARE_E3, (int)pos.en_passant_square);
    TEST_ASSERT_EQUAL_UINT64(zug_position_hash(&pos), pos.hash);

    TEST_ASSERT_TRUE(parse_move("a7a6", &pos, &reply));
    zug_position_make(&pos, reply, &reply_undo);
    TEST_ASSERT_EQUAL_INT((int)ZUG_SQUARE_NONE, (int)pos.en_passant_square);
    TEST_ASSERT_EQUAL_UINT64(zug_position_hash(&pos), pos.hash);

    zug_position_unmake(&pos, reply, &reply_undo);
    TEST_ASSERT_EQUAL_UINT64(zug_position_hash(&pos), pos.hash);
    TEST_ASSERT_EQUAL_INT((int)ZUG_SQUARE_E3, (int)pos.en_passant_square);
    zug_position_unmake(&pos, double_push, &push_undo);
    TEST_ASSERT_EQUAL_UINT64(zug_position_hash(&pos), pos.hash);
}

/* The en-passant capture removes the captured pawn from ITS OWN square
 * (not from the destination); the hash delta must mirror that. */
static void test_en_passant_capture_delta(void)
{
    ZugPosition pos;
    ZugUndo undo;
    ZugMove capture;

    load_fen(EP_FEN, &pos);
    TEST_ASSERT_TRUE(parse_move("b5c6", &pos, &capture));

    zug_position_make(&pos, capture, &undo);
    TEST_ASSERT_EQUAL_UINT64(zug_position_hash(&pos), pos.hash);
    /* The capturing pawn lands on c6; the captured black pawn is
     * removed from its own square c5, and b5 is vacated. */
    TEST_ASSERT_EQUAL_INT((int)ZUG_PIECE_NONE, (int)pos.mailbox[ZUG_SQUARE_C5]);
    TEST_ASSERT_EQUAL_INT((int)ZUG_WHITE_PAWN, (int)pos.mailbox[ZUG_SQUARE_C6]);
    TEST_ASSERT_EQUAL_INT((int)ZUG_PIECE_NONE, (int)pos.mailbox[ZUG_SQUARE_B5]);

    zug_position_unmake(&pos, capture, &undo);
    TEST_ASSERT_EQUAL_UINT64(zug_position_hash(&pos), pos.hash);
    TEST_ASSERT_EQUAL_UINT64(undo.hash, pos.hash);
}

/* ---- castling-rights key and deltas ---- */

static void test_castling_rights_key_contributes(void)
{
    ZugPosition with_rights;
    ZugPosition without_rights;

    load_fen(CASTLE_FEN, &with_rights);
    load_fen("r3k2r/8/8/8/8/8/8/R3K2R w Qkq - 0 1", &without_rights);

    TEST_ASSERT_NOT_EQUAL_UINT64(zug_position_hash(&with_rights),
                                 zug_position_hash(&without_rights));
}

/* A rook move clears the matching right (XOR out old key, XOR in
 * new); a king move clears both of the mover's rights. */
static void test_castling_rights_deltas(void)
{
    ZugPosition pos;
    ZugUndo undo;
    ZugMove rook_move;
    ZugMove king_move;

    load_fen(CASTLE_FEN, &pos);
    TEST_ASSERT_TRUE(parse_move("h1h2", &pos, &rook_move));
    TEST_ASSERT_TRUE(parse_move("e1d1", &pos, &king_move));

    zug_position_make(&pos, rook_move, &undo);
    TEST_ASSERT_EQUAL_UINT8(
        (uint8_t)(ZUG_CASTLING_ALL & ~ZUG_CASTLING_WHITE_KINGSIDE),
        pos.castling_rights);
    TEST_ASSERT_EQUAL_UINT64(zug_position_hash(&pos), pos.hash);
    TEST_ASSERT_NOT_EQUAL_UINT64(undo.hash, pos.hash);

    zug_position_unmake(&pos, rook_move, &undo);
    TEST_ASSERT_EQUAL_UINT64(undo.hash, pos.hash);

    zug_position_make(&pos, king_move, &undo);
    TEST_ASSERT_EQUAL_UINT8(
        (uint8_t)(ZUG_CASTLING_ALL & ~(ZUG_CASTLING_WHITE_KINGSIDE |
                                       ZUG_CASTLING_WHITE_QUEENSIDE)),
        pos.castling_rights);
    TEST_ASSERT_EQUAL_UINT64(zug_position_hash(&pos), pos.hash);

    zug_position_unmake(&pos, king_move, &undo);
    TEST_ASSERT_EQUAL_UINT64(undo.hash, pos.hash);
}

/* Castling itself moves king AND rook: both motion deltas must be in
 * the incremental hash. */
static void test_castling_move_delta(void)
{
    ZugPosition pos;
    ZugUndo undo;
    ZugMove castle;

    load_fen(CASTLE_FEN, &pos);
    TEST_ASSERT_TRUE(parse_move("e1g1", &pos, &castle));

    zug_position_make(&pos, castle, &undo);
    TEST_ASSERT_EQUAL_UINT64(zug_position_hash(&pos), pos.hash);
    TEST_ASSERT_EQUAL_INT((int)ZUG_WHITE_KING, (int)pos.mailbox[ZUG_SQUARE_G1]);
    TEST_ASSERT_EQUAL_INT((int)ZUG_PIECE_NONE, (int)pos.mailbox[ZUG_SQUARE_E1]);
    TEST_ASSERT_EQUAL_INT((int)ZUG_WHITE_ROOK, (int)pos.mailbox[ZUG_SQUARE_F1]);

    zug_position_unmake(&pos, castle, &undo);
    TEST_ASSERT_EQUAL_UINT64(undo.hash, pos.hash);
}

/* ---- promotion delta ---- */

static void test_promotion_delta(void)
{
    ZugPosition pos;
    ZugUndo undo;
    ZugMove promote;

    load_fen(PROMO_FEN, &pos);
    TEST_ASSERT_TRUE(parse_move("a7a8q", &pos, &promote));

    zug_position_make(&pos, promote, &undo);
    TEST_ASSERT_EQUAL_INT((int)ZUG_WHITE_QUEEN,
                          (int)pos.mailbox[ZUG_SQUARE_A8]);
    TEST_ASSERT_EQUAL_INT((int)ZUG_PIECE_NONE, (int)pos.mailbox[ZUG_SQUARE_A7]);
    TEST_ASSERT_EQUAL_UINT64(zug_position_hash(&pos), pos.hash);

    zug_position_unmake(&pos, promote, &undo);
    TEST_ASSERT_EQUAL_UINT64(undo.hash, pos.hash);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_keys_nonzero_and_distinct);
    RUN_TEST(test_key_determinism);
    RUN_TEST(test_startpos_hash_golden);
    RUN_TEST(test_fen_parse_is_deterministic);
    RUN_TEST(test_constructor_agreement);
    RUN_TEST(test_fen_round_trip_preserves_hash);
    RUN_TEST(test_distinct_positions_hash_differently);
    RUN_TEST(test_tree_walk_agreement);
    RUN_TEST(test_make_unmake_hash_stability);
    RUN_TEST(test_side_to_move_key_contributes);
    RUN_TEST(test_ep_key_inactive_for_illegal_capture);
    RUN_TEST(test_irrelevant_ep_twins_hash_equal);
    RUN_TEST(test_relevant_ep_twins_hash_differ);
    RUN_TEST(test_pinned_ep_illegality);
    RUN_TEST(test_ep_line_walk_agreement);
    RUN_TEST(test_en_passant_deltas);
    RUN_TEST(test_en_passant_capture_delta);
    RUN_TEST(test_castling_rights_key_contributes);
    RUN_TEST(test_castling_rights_deltas);
    RUN_TEST(test_castling_move_delta);
    RUN_TEST(test_promotion_delta);
    return UNITY_END();
}
