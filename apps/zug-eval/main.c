#include <inttypes.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "zug/eval.h"
#include "zug/fen.h"
#include "zug/position.h"
#include "zug/version.h"

enum {
    ZUG_EXIT_OK = 0,
    ZUG_EXIT_RUNTIME = 1,
    ZUG_EXIT_USAGE = 2,
    ZUG_EXIT_INVALID_FEN = 3,
};

static void print_usage(FILE *stream)
{
    fputs("Usage: zug-eval (--startpos | --fen <FEN>)\n"
          "\n"
          "Evaluate a position with the classical static evaluation.\n"
          "\n"
          "Prints one line per evaluation term (split by color), the\n"
          "color totals, and the evaluation in integer centipawns from\n"
          "White's perspective (positive = advantage for White). The\n"
          "score does not depend on the side to move.\n"
          "\n"
          "Position source (exactly one required):\n"
          "      --startpos     Evaluate the standard starting position\n"
          "      --fen <FEN>    Evaluate the position in a FEN string\n"
          "\n"
          "Options:\n"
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

static int print_term_line(const char *name, const ZugEvalTerm *term)
{
    return printf("%s: white=%" PRId32 " black=%" PRId32 "\n", name,
                  term->white, term->black);
}

int main(int argc, char **argv)
{
    bool want_startpos = false;
    const char *fen_string = NULL;
    int source_count = 0;
    ZugPosition pos;

    if (argc == 1) {
        fputs("zug-eval: no position specified (use --startpos or --fen)\n"
              "zug-eval: try 'zug-eval --help'\n",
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
            if (printf("zug-eval %s\n", zug_version_string()) < 0) {
                return ZUG_EXIT_RUNTIME;
            }
            return ZUG_EXIT_OK;
        }
        if (strcmp(arg, "--startpos") == 0) {
            want_startpos = true;
            ++source_count;
        } else if (strcmp(arg, "--fen") == 0) {
            if (i + 1 >= argc) {
                fputs("zug-eval: --fen requires a FEN string argument\n"
                      "zug-eval: try 'zug-eval --help'\n",
                      stderr);
                return ZUG_EXIT_USAGE;
            }
            fen_string = argv[++i];
            ++source_count;
        } else {
            fprintf(stderr, "zug-eval: unknown option '%s'\n", arg);
            fputs("zug-eval: try 'zug-eval --help'\n", stderr);
            return ZUG_EXIT_USAGE;
        }
    }

    if (source_count == 0) {
        fputs("zug-eval: no position specified (use --startpos or --fen)\n"
              "zug-eval: try 'zug-eval --help'\n",
              stderr);
        return ZUG_EXIT_USAGE;
    }
    if (source_count > 1) {
        fputs("zug-eval: conflicting position sources\n"
              "zug-eval: use exactly one of --startpos or --fen <FEN>\n"
              "zug-eval: try 'zug-eval --help'\n",
              stderr);
        return ZUG_EXIT_USAGE;
    }

    if (want_startpos) {
        zug_position_startpos(&pos);
    } else {
        ZugFenError fen_error = ZUG_FEN_OK;

        if (!zug_fen_parse(fen_string, &pos, &fen_error)) {
            fprintf(stderr, "zug-eval: invalid FEN: %s\n",
                    zug_fen_error_string(fen_error));
            return ZUG_EXIT_INVALID_FEN;
        }
    }

    {
        ZugEvalTrace trace;
        ZugEvalScore score;
        int32_t total_white;
        int32_t total_black;

        zug_eval_trace(&pos, &trace);
        score = zug_eval(&pos);
        total_white =
            trace.material.white + trace.piece_square.white +
            trace.doubled_pawns.white + trace.isolated_pawns.white +
            trace.passed_pawns.white + trace.bishop_pair.white +
            trace.tempo.white + trace.mobility.white + trace.king_safety.white +
            trace.pawn_shield.white + trace.endgame_phase.white +
            trace.passed_advancement.white + trace.rook_open_file.white;
        total_black =
            trace.material.black + trace.piece_square.black +
            trace.doubled_pawns.black + trace.isolated_pawns.black +
            trace.passed_pawns.black + trace.bishop_pair.black +
            trace.tempo.black + trace.mobility.black + trace.king_safety.black +
            trace.pawn_shield.black + trace.endgame_phase.black +
            trace.passed_advancement.black + trace.rook_open_file.black;

        if (print_term_line("material", &trace.material) < 0 ||
            print_term_line("piece_square", &trace.piece_square) < 0 ||
            print_term_line("doubled_pawns", &trace.doubled_pawns) < 0 ||
            print_term_line("isolated_pawns", &trace.isolated_pawns) < 0 ||
            print_term_line("passed_pawns", &trace.passed_pawns) < 0 ||
            print_term_line("bishop_pair", &trace.bishop_pair) < 0 ||
            print_term_line("tempo", &trace.tempo) < 0 ||
            print_term_line("mobility", &trace.mobility) < 0 ||
            print_term_line("king_safety", &trace.king_safety) < 0 ||
            print_term_line("pawn_shield", &trace.pawn_shield) < 0 ||
            print_term_line("endgame_phase", &trace.endgame_phase) < 0 ||
            print_term_line("passed_advancement", &trace.passed_advancement) <
                0 ||
            print_term_line("rook_open_file", &trace.rook_open_file) < 0 ||
            printf("total: white=%" PRId32 " black=%" PRId32 "\n", total_white,
                   total_black) < 0 ||
            printf("evaluation: %" PRId32 "\n", score) < 0) {
            return ZUG_EXIT_RUNTIME;
        }
    }
    return ZUG_EXIT_OK;
}
