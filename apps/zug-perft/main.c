#include <errno.h>
#include <inttypes.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "zug/fen.h"
#include "zug/perft.h"
#include "zug/position.h"
#include "zug/version.h"

enum {
    ZUG_EXIT_OK = 0,
    ZUG_EXIT_RUNTIME = 1,
    ZUG_EXIT_USAGE = 2,
    ZUG_EXIT_INVALID_FEN = 3,
};

/* Bounds on --depth. The perft function itself takes any non-negative
 * int, but a depth beyond this range is a usage error here: values
 * that far exceed the practical tree depth are rejected rather than
 * sent into a run that would take longer than the user's lifetime. */
enum {
    ZUG_MAX_DEPTH = 100
};

static void print_usage(FILE *stream)
{
    fputs("Usage: zug-perft (--startpos | --fen <FEN>) --depth <N> "
          "[--divide]\n"
          "\n"
          "Count the perft leaf nodes from a position to a depth.\n"
          "\n"
          "Position source (exactly one required):\n"
          "      --startpos     Count from the standard starting position\n"
          "      --fen <FEN>    Count from the position in a FEN string\n"
          "\n"
          "Options:\n"
          "      --depth <N>    Count to depth N (non-negative integer,\n"
          "                     at most once)\n"
          "      --divide       Print one line per legal root move with\n"
          "                     its perft(depth - 1) count, then a Total\n"
          "                     line (requires --depth 1 or more)\n"
          "  -h, --help         Show this help and exit\n"
          "      --version      Show version and exit\n"
          "\n"
          "Exit codes:\n"
          "  0  success\n"
          "  1  runtime failure\n"
          "  2  invalid command-line arguments\n"
          "  3  invalid FEN\n",
          stream);
}

static bool parse_depth(const char *text, int *depth)
{
    char *end = NULL;
    long value;

    if (text == NULL || text[0] == '\0') {
        return false;
    }
    errno = 0;
    value = strtol(text, &end, 10);
    if (errno == ERANGE || end == text || *end != '\0') {
        return false;
    }
    if (value < 0 || value > ZUG_MAX_DEPTH) {
        return false;
    }
    *depth = (int)value;
    return true;
}

typedef struct DivideContext {
    uint64_t total;
    bool failed;
} DivideContext;

static int divide_callback(const char *uci_name, uint64_t count, void *user)
{
    DivideContext *ctx = (DivideContext *)user;

    if (printf("%s %" PRIu64 "\n", uci_name, count) < 0) {
        ctx->failed = true;
        return 1;
    }
    ctx->total += count;
    return 0;
}

int main(int argc, char **argv)
{
    bool want_startpos = false;
    bool want_divide = false;
    bool have_depth = false;
    int depth = 0;
    const char *fen_string = NULL;
    int source_count = 0;
    ZugPosition pos;

    if (argc == 1) {
        fputs("zug-perft: no position specified (use --startpos or --fen)\n"
              "zug-perft: try 'zug-perft --help'\n",
              stderr);
        return ZUG_EXIT_USAGE;
    }

    for (int i = 1; i < argc; ++i) {
        const char *arg = argv[i];

        if (strcmp(arg, "-h") == 0 || strcmp(arg, "--help") == 0) {
            print_usage(stdout);
            return ZUG_EXIT_OK;
        }
        if (strcmp(arg, "--version") == 0) {
            if (printf("zug-perft %s\n", zug_version_string()) < 0) {
                return ZUG_EXIT_RUNTIME;
            }
            return ZUG_EXIT_OK;
        }
        if (strcmp(arg, "--startpos") == 0) {
            want_startpos = true;
            ++source_count;
        } else if (strcmp(arg, "--fen") == 0) {
            if (i + 1 >= argc) {
                fputs("zug-perft: --fen requires a FEN string argument\n"
                      "zug-perft: try 'zug-perft --help'\n",
                      stderr);
                return ZUG_EXIT_USAGE;
            }
            fen_string = argv[++i];
            ++source_count;
        } else if (strcmp(arg, "--depth") == 0) {
            if (have_depth) {
                fputs("zug-perft: --depth may be given at most once\n"
                      "zug-perft: try 'zug-perft --help'\n",
                      stderr);
                return ZUG_EXIT_USAGE;
            }
            if (i + 1 >= argc) {
                fputs("zug-perft: --depth requires an argument\n"
                      "zug-perft: try 'zug-perft --help'\n",
                      stderr);
                return ZUG_EXIT_USAGE;
            }
            if (!parse_depth(argv[++i], &depth)) {
                fprintf(stderr,
                        "zug-perft: invalid --depth value '%s' (expected "
                        "a non-negative integer at most %d)\n",
                        argv[i], ZUG_MAX_DEPTH);
                fputs("zug-perft: try 'zug-perft --help'\n", stderr);
                return ZUG_EXIT_USAGE;
            }
            have_depth = true;
        } else if (strcmp(arg, "--divide") == 0) {
            if (want_divide) {
                fputs("zug-perft: --divide may be given at most once\n"
                      "zug-perft: try 'zug-perft --help'\n",
                      stderr);
                return ZUG_EXIT_USAGE;
            }
            want_divide = true;
        } else {
            fprintf(stderr, "zug-perft: unknown option '%s'\n", arg);
            fputs("zug-perft: try 'zug-perft --help'\n", stderr);
            return ZUG_EXIT_USAGE;
        }
    }

    if (source_count == 0) {
        fputs("zug-perft: no position specified (use --startpos or --fen)\n"
              "zug-perft: try 'zug-perft --help'\n",
              stderr);
        return ZUG_EXIT_USAGE;
    }
    if (source_count > 1) {
        fputs("zug-perft: conflicting position sources\n"
              "zug-perft: use exactly one of --startpos or --fen <FEN>\n"
              "zug-perft: try 'zug-perft --help'\n",
              stderr);
        return ZUG_EXIT_USAGE;
    }
    if (!have_depth) {
        fputs("zug-perft: no --depth specified\n"
              "zug-perft: try 'zug-perft --help'\n",
              stderr);
        return ZUG_EXIT_USAGE;
    }
    if (want_divide && depth == 0) {
        fputs("zug-perft: --divide requires --depth 1 or more\n"
              "zug-perft: try 'zug-perft --help'\n",
              stderr);
        return ZUG_EXIT_USAGE;
    }

    if (want_startpos) {
        zug_position_startpos(&pos);
    } else {
        ZugFenError fen_error = ZUG_FEN_OK;

        if (!zug_fen_parse(fen_string, &pos, &fen_error)) {
            fprintf(stderr, "zug-perft: invalid FEN: %s\n",
                    zug_fen_error_string(fen_error));
            return ZUG_EXIT_INVALID_FEN;
        }
    }

    if (want_divide) {
        DivideContext ctx = {0, false};

        zug_perft_divide(&pos, depth, divide_callback, &ctx);
        if (ctx.failed) {
            return ZUG_EXIT_RUNTIME;
        }
        if (printf("Total %" PRIu64 "\n", ctx.total) < 0) {
            return ZUG_EXIT_RUNTIME;
        }
        return ZUG_EXIT_OK;
    }

    {
        uint64_t nodes = zug_perft(&pos, depth);

        if (printf("%" PRIu64 "\n", nodes) < 0) {
            return ZUG_EXIT_RUNTIME;
        }
    }
    return ZUG_EXIT_OK;
}
