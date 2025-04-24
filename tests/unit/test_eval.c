#include <stdint.h>
#include <string.h>

#include "unity.h"
#include "zug/eval.h"
#include "zug/fen.h"
#include "zug/hash.h"
#include "zug/position.h"
#include "zug/types.h"

#define START_FEN "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"
#define KIWIPETE_FEN                                                           \
    "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1"
#define CPW3_FEN "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1"

void setUp(void) {}

void tearDown(void) {}

static void load_fen(const char *fen, ZugPosition *pos)
{
    ZugFenError error = ZUG_FEN_OK;

    TEST_ASSERT_TRUE_MESSAGE(zug_fen_parse(fen, pos, &error), fen);
    TEST_ASSERT_EQUAL_INT(ZUG_FEN_OK, error);
}

/* Sum every trace term independently from the scalar evaluator. */
static int32_t hand_total(const ZugEvalTrace *trace)
{
    return (trace->material.white - trace->material.black) +
           (trace->piece_square.white - trace->piece_square.black) +
           (trace->tempo.white - trace->tempo.black);
}

static char swap_case(char c)
{
    if (c >= 'a' && c <= 'z') {
        return (char)(c - 'a' + 'A');
    }
    if (c >= 'A' && c <= 'Z') {
        return (char)(c - 'A' + 'a');
    }
    return c;
}

/* Build the FEN of the mirror position: every piece color-swapped and
 * rank-flipped (square s -> s ^ 56), side to move flipped. The test
 * positions carry no castling rights or en passant. */
static void build_mirror_fen(const char *fen, char *out, size_t out_size)
{
    ZugPosition pos;
    size_t offset = 0;
    int written;

    load_fen(fen, &pos);

    for (int rank = ZUG_RANK_8; rank >= ZUG_RANK_1; --rank) {
        int empty = 0;

        for (int file = ZUG_FILE_A; file < ZUG_FILE_COUNT; ++file) {
            int square = rank * ZUG_FILE_COUNT + file;
            ZugPiece piece = pos.mailbox[square ^ 56];

            if (piece == ZUG_PIECE_NONE) {
                ++empty;
                continue;
            }
            if (empty > 0) {
                TEST_ASSERT_TRUE(offset + 1 < out_size);
                out[offset++] = (char)('0' + empty);
                empty = 0;
            }
            TEST_ASSERT_TRUE(offset + 1 < out_size);
            out[offset++] = swap_case(zug_piece_char(piece));
        }
        if (empty > 0) {
            TEST_ASSERT_TRUE(offset + 1 < out_size);
            out[offset++] = (char)('0' + empty);
        }
        if (rank > ZUG_RANK_1) {
            TEST_ASSERT_TRUE(offset + 1 < out_size);
            out[offset++] = '/';
        }
    }
    TEST_ASSERT_TRUE(offset + 1 < out_size);
    out[offset] = '\0';

    written = snprintf(out + offset, out_size - offset, " %c - - %d %d",
                       (pos.side_to_move == ZUG_WHITE) ? 'b' : 'w',
                       pos.halfmove_clock, pos.fullmove_number);
    TEST_ASSERT_TRUE(written > 0 && (size_t)written < out_size - offset);
}

/* ---- startpos oracle ---- */

static void test_startpos_is_zero(void)
{
    ZugPosition pos;
    ZugEvalTrace trace;

    zug_position_startpos(&pos);
    memset(&trace, 0xAA, sizeof(trace));
    zug_eval_trace(&pos, &trace);

    /* Perfect symmetry: every term's white contribution equals its
     * black contribution. */
    TEST_ASSERT_EQUAL_INT32(trace.material.white, trace.material.black);
    TEST_ASSERT_EQUAL_INT32(trace.piece_square.white, trace.piece_square.black);
    TEST_ASSERT_EQUAL_INT32(10, trace.tempo.white);
    TEST_ASSERT_EQUAL_INT32(0, trace.tempo.black);

    /* Classical material sanity:
     * 8*100 + 2*320 + 2*330 + 2*500 + 900 = 4000. */
    TEST_ASSERT_EQUAL_INT32(4000, trace.material.white);

    TEST_ASSERT_EQUAL_INT32(10, zug_eval(&pos));
    TEST_ASSERT_EQUAL_INT32(10, zug_eval_trace_total(&trace));
}

/* ---- material goldens (term-isolated) ---- */

static void test_material_goldens(void)
{
    ZugPosition pos;
    ZugEvalTrace trace;

    /* White up a rook. */
    load_fen("4k3/8/8/8/8/8/8/R3K3 w - - 0 1", &pos);
    zug_eval_trace(&pos, &trace);
    TEST_ASSERT_EQUAL_INT32(500, trace.material.white);
    TEST_ASSERT_EQUAL_INT32(0, trace.material.black);

    /* White up a queen. */
    load_fen("4k3/8/8/8/8/8/8/Q3K3 w - - 0 1", &pos);
    zug_eval_trace(&pos, &trace);
    TEST_ASSERT_EQUAL_INT32(900, trace.material.white);
    TEST_ASSERT_EQUAL_INT32(0, trace.material.black);

    /* Black up a knight (negative net). */
    load_fen("4k3/8/8/8/8/1n6/8/4K3 w - - 0 1", &pos);
    zug_eval_trace(&pos, &trace);
    TEST_ASSERT_EQUAL_INT32(0, trace.material.white);
    TEST_ASSERT_EQUAL_INT32(320, trace.material.black);

    /* Kings contribute nothing to material. */
    load_fen("4k3/8/8/8/8/8/8/4K3 w - - 0 1", &pos);
    zug_eval_trace(&pos, &trace);
    TEST_ASSERT_EQUAL_INT32(0, trace.material.white);
    TEST_ASSERT_EQUAL_INT32(0, trace.material.black);
}

/* ---- piece-square goldens ---- */

static void test_piece_square_goldens(void)
{
    ZugPosition pos;
    ZugEvalTrace trace;

    /* Lone white knight on c3 vs. on the a1 corner; kings mirrored
     * (e1/e8) so their PST contributions cancel (both index 0).
     * Knight table: c3 = +10, a1 = -50; the eval difference must
     * equal the table difference (10 - (-50) = 60). */
    load_fen("4k3/8/8/8/8/2N5/8/4K3 w - - 0 1", &pos);
    zug_eval_trace(&pos, &trace);
    TEST_ASSERT_EQUAL_INT32(10, trace.piece_square.white);
    TEST_ASSERT_EQUAL_INT32(0, trace.piece_square.black);
    TEST_ASSERT_EQUAL_INT32(340, zug_eval(&pos));

    load_fen("4k3/8/8/8/8/8/8/N3K3 w - - 0 1", &pos);
    zug_eval_trace(&pos, &trace);
    TEST_ASSERT_EQUAL_INT32(-50, trace.piece_square.white);
    TEST_ASSERT_EQUAL_INT32(0, trace.piece_square.black);
    TEST_ASSERT_EQUAL_INT32(280, zug_eval(&pos));

    /* White pawn e4: pawn table e4 = +20. */
    load_fen("4k3/8/8/8/4P3/8/8/4K3 w - - 0 1", &pos);
    zug_eval_trace(&pos, &trace);
    TEST_ASSERT_EQUAL_INT32(20, trace.piece_square.white);
    TEST_ASSERT_EQUAL_INT32(0, trace.piece_square.black);

    /* Black pawn e5 indexes the table at e5 ^ 56 = e4 (the vertical
     * mirror), so Black's bonus is the mirror image of White's. */
    load_fen("4k3/8/8/4p3/8/8/8/4K3 w - - 0 1", &pos);
    zug_eval_trace(&pos, &trace);
    TEST_ASSERT_EQUAL_INT32(0, trace.piece_square.white);
    TEST_ASSERT_EQUAL_INT32(20, trace.piece_square.black);
}

/* ---- doubled pawns ---- */


/* ---- isolated pawns ---- */


/* ---- passed pawns ---- */


/* ---- bishop pair ---- */


/* ---- trace sums to the scalar ---- */

static void test_trace_sums_to_scalar(void)
{
    static const char *fens[] = {
        START_FEN,
        KIWIPETE_FEN,
        CPW3_FEN,
        "4k3/8/8/8/4P3/8/8/4K3 w - - 0 1",
        "4k3/8/8/3P4/3P4/3P4/8/4K3 w - - 0 1",
        "4k3/8/8/8/8/8/P1P5/4K3 w - - 0 1",
        "4k3/8/b7/8/8/5b2/8/2B1KB2 w - - 0 1",
    };

    for (size_t i = 0; i < sizeof(fens) / sizeof(fens[0]); ++i) {
        ZugPosition pos;
        ZugEvalTrace trace;
        ZugEvalScore scalar;

        load_fen(fens[i], &pos);
        zug_eval_trace(&pos, &trace);
        scalar = zug_eval(&pos);

        TEST_ASSERT_EQUAL_INT32_MESSAGE(scalar, zug_eval_trace_total(&trace),
                                        fens[i]);
        TEST_ASSERT_EQUAL_INT32_MESSAGE(scalar, hand_total(&trace), fens[i]);
    }
}

/* ---- side-to-move tempo ---- */

static void test_side_to_move_tempo(void)
{
    ZugPosition white_pos;
    ZugPosition black_pos;

    load_fen(START_FEN, &white_pos);
    load_fen("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR b KQkq - 0 1",
             &black_pos);
    TEST_ASSERT_EQUAL_INT32(20, zug_eval(&white_pos) - zug_eval(&black_pos));

    load_fen("4k3/8/8/8/8/8/8/R3K3 w - - 0 1", &white_pos);
    load_fen("4k3/8/8/8/8/8/8/R3K3 b - - 0 1", &black_pos);
    TEST_ASSERT_EQUAL_INT32(20, zug_eval(&white_pos) - zug_eval(&black_pos));
}

/* ---- mirror symmetry ----
 *
 * The evaluation is white-perspective and side-to-move independent,
 * so the mirror (color-swap + rank-flip + stm-flip) negates the
 * score: eval(mirror(P)) == -eval(P). A term that treated the colors
 * differently (wrong passed-pawn direction, wrong PST orientation)
 * would break this. */

static void check_mirror_pair(const char *fen)
{
    ZugPosition pos;
    ZugPosition mirror_pos;
    char mirror_fen[ZUG_FEN_STRING_SIZE];

    load_fen(fen, &pos);
    build_mirror_fen(fen, mirror_fen, sizeof(mirror_fen));
    load_fen(mirror_fen, &mirror_pos);

    TEST_ASSERT_EQUAL_INT32_MESSAGE(zug_eval(&pos), -zug_eval(&mirror_pos),
                                    fen);
}

static void test_mirror_symmetry(void)
{
    ZugPosition pos;

    /* Pawn structure remains a color-negation relationship, with the
     * side-to-move tempo mirrored by the transformed position. */
    load_fen("4k3/8/8/8/4P3/8/8/4K3 w - - 0 1", &pos);
    TEST_ASSERT_EQUAL_INT32(130, zug_eval(&pos));
    load_fen("4k3/8/8/4p3/8/8/8/4K3 b - - 0 1", &pos);
    TEST_ASSERT_EQUAL_INT32(-130, zug_eval(&pos));
    check_mirror_pair("4k3/8/8/8/4P3/8/8/4K3 w - - 0 1");

    /* Asymmetric material. */
    check_mirror_pair("4k3/8/8/8/8/8/8/R3K3 w - - 0 1");

    /* Asymmetric two-pawn structure. */
    check_mirror_pair("4k3/8/8/2P5/8/1P6/8/4K3 w - - 0 1");
}

/* ---- golden totals (observed, pinned) ----
 *
 * Observed values, byte-identical between the debug-clang and
 * debug-gcc binaries before pinning. The per-term values are
 * hand-derived from the term definitions. */

static void test_golden_totals(void)
{
    ZugPosition pos;
    ZugEvalTrace trace;

    /* Kiwipete: material even (4000/4000), PST 130/25, tempo 10. */
    load_fen(KIWIPETE_FEN, &pos);
    zug_eval_trace(&pos, &trace);
    TEST_ASSERT_EQUAL_INT32(4000, trace.material.white);
    TEST_ASSERT_EQUAL_INT32(4000, trace.material.black);
    TEST_ASSERT_EQUAL_INT32(130, trace.piece_square.white);
    TEST_ASSERT_EQUAL_INT32(25, trace.piece_square.black);
    TEST_ASSERT_EQUAL_INT32(115, zug_eval(&pos));

    /* CPW3: material even (800/800), PST -35/-15, tempo 10. */
    load_fen(CPW3_FEN, &pos);
    zug_eval_trace(&pos, &trace);
    TEST_ASSERT_EQUAL_INT32(800, trace.material.white);
    TEST_ASSERT_EQUAL_INT32(800, trace.material.black);
    TEST_ASSERT_EQUAL_INT32(-35, trace.piece_square.white);
    TEST_ASSERT_EQUAL_INT32(-15, trace.piece_square.black);
    TEST_ASSERT_EQUAL_INT32(-10, zug_eval(&pos));
}

/* ---- determinism ---- */

static void test_determinism(void)
{
    ZugPosition pos;
    ZugPosition pos2;
    ZugEvalScore first;

    load_fen(KIWIPETE_FEN, &pos);
    first = zug_eval(&pos);
    for (int i = 0; i < 8; ++i) {
        TEST_ASSERT_EQUAL_INT32(first, zug_eval(&pos));
    }

    load_fen(KIWIPETE_FEN, &pos2);
    TEST_ASSERT_EQUAL_INT32(first, zug_eval(&pos2));
}

/* ---- position safety (evaluation is const) ---- */

static void test_position_safety(void)
{
    ZugPosition pos;
    ZugPosition snapshot;
    ZugEvalTrace trace;

    load_fen(KIWIPETE_FEN, &pos);
    memcpy(&snapshot, &pos, sizeof(pos));

    (void)zug_eval(&pos);
    zug_eval_trace(&pos, &trace);
    (void)zug_eval_trace_total(&trace);

    TEST_ASSERT_EQUAL_MEMORY(&snapshot, &pos, sizeof(pos));
    TEST_ASSERT_EQUAL_UINT64(zug_position_hash(&pos), pos.hash);
    TEST_ASSERT_TRUE(zug_position_is_valid(&pos));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_startpos_is_zero);
    RUN_TEST(test_material_goldens);
    RUN_TEST(test_piece_square_goldens);
    RUN_TEST(test_trace_sums_to_scalar);
    RUN_TEST(test_side_to_move_tempo);
    RUN_TEST(test_mirror_symmetry);
    RUN_TEST(test_golden_totals);
    RUN_TEST(test_determinism);
    RUN_TEST(test_position_safety);
    return UNITY_END();
}
