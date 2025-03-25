#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#include "zug/fen.h"
#include "zug/move.h"
#include "zug/search.h"
#include "zug/version.h"

enum {
    ZUG_EXIT_OK = 0,
    ZUG_EXIT_USAGE = 2,
    ZUG_EXIT_BENCHMARK = 6,
};

typedef struct BenchCase {
    const char *fen;
    const char *best_move;
    uint64_t nodes;
    int depth;
    int32_t score;
} BenchCase;

static const BenchCase BENCH_CASES[] = {
    {.fen = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1",
     .best_move = "e2e4",
     .nodes = 41,
     .depth = 1,
     .score = 44},
    {.fen = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1",
     .best_move = "e2e4",
     .nodes = 320,
     .depth = 2,
     .score = 10},
    {.fen =
         "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1",
     .best_move = "e2a6",
     .nodes = 913,
     .depth = 2,
     .score = 242},
    {.fen = "6k1/5ppp/8/8/8/8/8/R3K3 w - - 0 1",
     .best_move = "a1a8",
     .nodes = 867,
     .depth = 3,
     .score = 99999},
    {.fen = "4k3/8/8/8/8/3q4/8/3RK3 w - - 0 1",
     .best_move = "d1d3",
     .nodes = 33,
     .depth = 2,
     .score = 552},
    {.fen = "4k3/3ppp2/8/8/8/8/3PPP2/4K3 w - - 0 1",
     .best_move = "d2d4",
     .nodes = 732,
     .depth = 4,
     .score = 10},
};

enum {
    BENCH_CASE_COUNT = sizeof(BENCH_CASES) / sizeof(BENCH_CASES[0])
};

static void print_usage(FILE *stream)
{
    fputs("Usage: zug-bench [OPTION]\n\n"
          "Run the deterministic Zug search benchmark.\n\n"
          "Options:\n"
          "  -h, --help     Show this help and exit\n"
          "      --version  Show version and exit\n",
          stream);
}

int main(int argc, char **argv)
{
    uint64_t total_nodes = 0;
    int failures = 0;

    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            print_usage(stdout);
            return ZUG_EXIT_OK;
        }
        if (strcmp(argv[i], "--version") == 0) {
            printf("zug-bench %s\n", zug_version_string());
            return ZUG_EXIT_OK;
        }
        fprintf(stderr, "zug-bench: unknown option '%s'\n", argv[i]);
        return ZUG_EXIT_USAGE;
    }

    for (size_t i = 0; i < BENCH_CASE_COUNT; ++i) {
        ZugPosition position;
        ZugSearchOptions options;
        ZugSearchResult result;
        char move_name[ZUG_MOVE_NAME_SIZE];
        const char *actual_move = "none";

        if (!zug_fen_parse(BENCH_CASES[i].fen, &position, NULL)) {
            fprintf(stderr, "zug-bench: invalid benchmark FEN %zu\n", i + 1);
            return ZUG_EXIT_BENCHMARK;
        }
        options.depth = BENCH_CASES[i].depth;
        options.table = NULL;
        zug_search(&position, &options, &result);
        if (!zug_move_is_none(result.best_move) &&
            zug_move_name(result.best_move, move_name, sizeof(move_name)) >=
                0) {
            actual_move = move_name;
        }
        printf("bench %zu fen %s depth %d bestmove %s score %" PRId32
               " nodes %" PRIu64 "\n",
               i + 1, BENCH_CASES[i].fen, BENCH_CASES[i].depth, actual_move,
               result.score, result.nodes);
        total_nodes += result.nodes;
        if (strcmp(actual_move, BENCH_CASES[i].best_move) != 0 ||
            result.score != BENCH_CASES[i].score ||
            result.nodes != BENCH_CASES[i].nodes) {
            fprintf(stderr,
                    "zug-bench: case %zu expected %s/%" PRId32 "/%" PRIu64
                    ", got %s/%" PRId32 "/%" PRIu64 "\n",
                    i + 1, BENCH_CASES[i].best_move, BENCH_CASES[i].score,
                    BENCH_CASES[i].nodes, actual_move, result.score,
                    result.nodes);
            failures = 1;
        }
    }
    printf("bench total nodes %" PRIu64 "\n", total_nodes);
    return failures == 0 ? ZUG_EXIT_OK : ZUG_EXIT_BENCHMARK;
}
