#include <inttypes.h>
#include <limits.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "zug/fen.h"
#include "zug/hash.h"
#include "zug/legal.h"
#include "zug/move.h"
#include "zug/movegen.h"
#include "zug/repetition.h"
#include "zug/search.h"
#include "zug/version.h"

enum {
    EXIT_OK = 0,
    EXIT_RUNTIME = 1,
    EXIT_USAGE = 2,
    EXIT_FEN = 3,
    EXIT_VERIFY = 4,
    DEFAULT_GAMES = 1,
    MAX_GAMES = 1024
};

typedef struct SelfplayOptions {
    const char *fen;
    bool startpos;
    int plies;
    int games;
    int depth;
    int movetime;
    const char *output;
    bool verify;
} SelfplayOptions;

static void usage(FILE *stream)
{
    fputs(
        "Usage: zug-selfplay (--startpos | --fen <FEN>) --plies <N> "
        "[--games <N>] (--depth <N> | --movetime <MS>) [OPTION]\n\n"
        "Run deterministic bounded self-play.\n\n"
        "Options:\n"
        "      --output <FILE>  Write the transcript to a file\n"
        "      --verify         Verify every transition and replay\n"
        "  -h, --help           Show this help and exit\n"
        "      --version        Show version and exit\n\n"
        "Games terminate on mate, stalemate, repetition, the fifty-move rule,\n"
        "insufficient material, or the requested ply bound.\n",
        stream);
}

static bool parse_positive(const char *text, int *value)
{
    char *end;
    long parsed;

    if (text == NULL || *text == '\0' || *text == '-') {
        return false;
    }
    parsed = strtol(text, &end, 10);
    if (*end != '\0' || parsed < 1 || parsed > INT_MAX) {
        return false;
    }
    *value = (int)parsed;
    return true;
}

static bool insufficient_material(const ZugPosition *pos)
{
    ZugBitboard major =
        pos->pieces[ZUG_PAWN] | pos->pieces[ZUG_ROOK] | pos->pieces[ZUG_QUEEN];
    int minors = zug_bb_popcount(pos->pieces[ZUG_KNIGHT]) +
                 zug_bb_popcount(pos->pieces[ZUG_BISHOP]);

    return major == 0 && minors <= 1;
}

static bool move_is_legal(const ZugPosition *pos, ZugMove move)
{
    ZugMove moves[ZUG_MOVE_LIST_MAX];
    size_t count = zug_move_gen_legal(pos, moves, ZUG_MOVE_LIST_MAX);

    for (size_t i = 0; i < count; ++i) {
        if (moves[i] == move) {
            return true;
        }
    }
    return false;
}

static int play_game(const SelfplayOptions *options, int game, FILE *output)
{
    ZugPosition position;
    ZugHistory history;
    ZugSearchOptions search_options = {
        .depth = options->depth,
        .table = NULL,
    };
    ZugIterativeOptions timed_options = {
        .max_depth = ZUG_SEARCH_MAX_DEPTH,
        .time_budget_ms = options->movetime,
        .table = NULL,
    };

    if (options->startpos) {
        zug_position_startpos(&position);
    } else if (!zug_fen_parse_legal(options->fen, &position, NULL)) {
        return EXIT_FEN;
    }
    zug_history_init(&history, position.hash);
    fprintf(output, "game %d start fen ", game);
    {
        char fen[ZUG_FEN_STRING_SIZE];
        if (zug_fen_format(&position, fen, sizeof(fen)) < 0) {
            return EXIT_RUNTIME;
        }
        fprintf(output, "%s hash 0x%016" PRIx64 "\n", fen, position.hash);
    }

    for (int ply = 0; ply < options->plies; ++ply) {
        ZugMove move;
        ZugSearchResult fixed_result;
        ZugIterativeResult timed_result;
        char move_name[ZUG_MOVE_NAME_SIZE];
        char fen[ZUG_FEN_STRING_SIZE];
        uint64_t before_hash = position.hash;
        ZugUndo undo;

        {
            ZugMove legal_moves[ZUG_MOVE_LIST_MAX];
            size_t legal_count =
                zug_move_gen_legal(&position, legal_moves, ZUG_MOVE_LIST_MAX);

            if (legal_count == 0 || position.halfmove_clock >= 100 ||
                zug_is_repetition(&history, position.hash, 3) ||
                insufficient_material(&position)) {
                fprintf(output, "game %d termination ply %d\n", game, ply);
                return EXIT_OK;
            }
        }
        if (options->depth > 0) {
            zug_search(&position, &search_options, &fixed_result);
            move = fixed_result.best_move;
        } else {
            zug_search_iterative(&position, &timed_options, &timed_result);
            move = timed_result.best_move;
        }
        if (zug_move_is_none(move) || !move_is_legal(&position, move) ||
            zug_move_name(move, move_name, sizeof(move_name)) < 0) {
            return EXIT_VERIFY;
        }
        zug_position_make(&position, move, &undo);
        if (!zug_history_push(&history, position.hash) ||
            position.hash != zug_position_hash(&position) ||
            !zug_position_is_valid(&position) ||
            zug_fen_format(&position, fen, sizeof(fen)) < 0) {
            return EXIT_VERIFY;
        }
        fprintf(output,
                "game %d ply %d move %s fen %s hash 0x%016" PRIx64
                " before 0x%016" PRIx64 "\n",
                game, ply + 1, move_name, fen, position.hash, before_hash);
    }
    fprintf(output, "game %d termination ply-limit\n", game);
    return EXIT_OK;
}

int main(int argc, char **argv)
{
    SelfplayOptions options = {.games = DEFAULT_GAMES};
    FILE *output = stdout;
    int source_count = 0;
    int mode_count = 0;
    int status = EXIT_OK;

    for (int i = 1; i < argc; ++i) {
        const char *arg = argv[i];

        if (strcmp(arg, "--help") == 0 || strcmp(arg, "-h") == 0) {
            usage(stdout);
            return EXIT_OK;
        }
        if (strcmp(arg, "--version") == 0) {
            printf("zug-selfplay %s\n", zug_version_string());
            return EXIT_OK;
        }
        if (strcmp(arg, "--startpos") == 0) {
            options.startpos = true;
            ++source_count;
        } else if (strcmp(arg, "--fen") == 0 && i + 1 < argc) {
            options.fen = argv[++i];
            ++source_count;
        } else if (strcmp(arg, "--plies") == 0 && i + 1 < argc) {
            if (!parse_positive(argv[++i], &options.plies)) {
                fputs("zug-selfplay: invalid --plies\n", stderr);
                return EXIT_USAGE;
            }
        } else if (strcmp(arg, "--games") == 0 && i + 1 < argc) {
            if (!parse_positive(argv[++i], &options.games) ||
                options.games > MAX_GAMES) {
                fputs("zug-selfplay: invalid --games\n", stderr);
                return EXIT_USAGE;
            }
        } else if (strcmp(arg, "--depth") == 0 && i + 1 < argc) {
            if (!parse_positive(argv[++i], &options.depth) ||
                options.depth > ZUG_SEARCH_MAX_DEPTH) {
                fputs("zug-selfplay: invalid --depth\n", stderr);
                return EXIT_USAGE;
            }
            ++mode_count;
        } else if (strcmp(arg, "--movetime") == 0 && i + 1 < argc) {
            if (!parse_positive(argv[++i], &options.movetime)) {
                fputs("zug-selfplay: invalid --movetime\n", stderr);
                return EXIT_USAGE;
            }
            ++mode_count;
        } else if (strcmp(arg, "--output") == 0 && i + 1 < argc) {
            options.output = argv[++i];
        } else if (strcmp(arg, "--verify") == 0) {
            options.verify = true;
        } else {
            fprintf(stderr, "zug-selfplay: invalid option '%s'\n", arg);
            return EXIT_USAGE;
        }
    }
    if (source_count != 1 || options.plies < 1 || mode_count != 1) {
        fputs("zug-selfplay: one source, --plies, and one search mode are "
              "required\n",
              stderr);
        return EXIT_USAGE;
    }
    if (options.output != NULL) {
        output = fopen(options.output, "wb");
        if (output == NULL) {
            fputs("zug-selfplay: cannot open output file\n", stderr);
            return EXIT_RUNTIME;
        }
    }
    for (int game = 1; game <= options.games; ++game) {
        status = play_game(&options, game, output);
        if (status != EXIT_OK) {
            break;
        }
    }
    if (options.output != NULL) {
        (void)fclose(output);
    }
    if (status == EXIT_VERIFY && options.verify) {
        fputs("zug-selfplay: verification failed\n", stderr);
    }
    return status;
}
