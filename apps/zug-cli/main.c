#include <inttypes.h>
#include <limits.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

#include "zug/eval.h"
#include "zug/fen.h"
#include "zug/format.h"
#include "zug/legal.h"
#include "zug/move.h"
#include "zug/movegen.h"
#include "zug/search.h"
#include "zug/time_control.h"
#include "zug/version.h"

enum {
    EXIT_OK = 0,
    EXIT_RUNTIME = 1,
    EXIT_USAGE = 2,
    HISTORY_MAX = 256
};

typedef struct CliState {
    ZugPosition position;
    ZugPosition history[HISTORY_MAX];
    size_t history_count;
} CliState;

static void usage(FILE *stream)
{
    fputs("Usage: zug-cli [--help | --version]\n\n"
          "Commands:\n"
          "  help, version, startpos, fen <FEN>, position\n"
          "  moves, play <MOVE>, go depth <N>, go movetime <MS>\n"
          "  go wtime <MS> btime <MS> [winc <MS>] [binc <MS>] [movestogo <N>]\n"
          "  undo, hash, fenout, new, quit\n\n"
          "Prompts are printed only when stdin is a TTY.\n",
          stream);
}

static void print_position(const CliState *state)
{
    char board[ZUG_BOARD_STRING_SIZE];
    char status[ZUG_STATUS_STRING_SIZE];

    if (zug_format_board(&state->position, board, sizeof(board)) >= 0 &&
        zug_format_status(&state->position, status, sizeof(status)) >= 0) {
        printf("%s\n%s", board, status);
    }
}

static bool push_history(CliState *state)
{
    if (state->history_count >= HISTORY_MAX) {
        return false;
    }
    state->history[state->history_count++] = state->position;
    return true;
}

static void print_search(const ZugPosition *position, int depth,
                         int64_t time_budget_ms)
{
    ZugIterativeOptions options = {
        .max_depth = depth > 0 ? depth : ZUG_SEARCH_MAX_DEPTH,
        .time_budget_ms = time_budget_ms,
        .table = NULL,
    };
    ZugIterativeResult result;
    char move_name[ZUG_MOVE_NAME_SIZE];

    zug_search_iterative(position, &options, &result);
    printf("info depth %d score %" PRId32 " nodes %" PRIu64 "\n",
           result.depth_completed, result.score, result.nodes);
    if (!zug_move_is_none(result.best_move) &&
        zug_move_name(result.best_move, move_name, sizeof(move_name)) >= 0) {
        printf("bestmove %s\n", move_name);
    } else {
        puts("bestmove 0000");
    }
}

static bool parse_nonnegative(const char *text, int *value)
{
    char *end;
    long parsed;

    if (text == NULL || *text == '\0' || *text == '-') {
        return false;
    }
    parsed = strtol(text, &end, 10);
    if (*end != '\0' || parsed < 0 || parsed > INT_MAX) {
        return false;
    }
    *value = (int)parsed;
    return true;
}

static bool parse_clock(char **tokens, size_t count, ZugTimeControl *control)
{
    bool has_wtime = false;
    bool has_btime = false;
    bool has_winc = false;
    bool has_binc = false;
    bool has_movestogo = false;

    *control = (ZugTimeControl){.side_to_move = ZUG_WHITE};
    for (size_t i = 1; i < count; ++i) {
        int value;
        bool *seen = NULL;

        if (strcmp(tokens[i], "wtime") == 0) {
            seen = &has_wtime;
        } else if (strcmp(tokens[i], "btime") == 0) {
            seen = &has_btime;
        } else if (strcmp(tokens[i], "winc") == 0) {
            seen = &has_winc;
        } else if (strcmp(tokens[i], "binc") == 0) {
            seen = &has_binc;
        } else if (strcmp(tokens[i], "movestogo") == 0) {
            seen = &has_movestogo;
        } else {
            return false;
        }
        if (*seen || i + 1 >= count) {
            return false;
        }
        ++i;
        if (!parse_nonnegative(tokens[i], &value)) {
            return false;
        }
        *seen = true;
        if (strcmp(tokens[i - 1], "wtime") == 0) {
            control->white_time_ms = value;
        } else if (strcmp(tokens[i - 1], "btime") == 0) {
            control->black_time_ms = value;
        } else if (strcmp(tokens[i - 1], "winc") == 0) {
            control->white_increment_ms = value;
        } else if (strcmp(tokens[i - 1], "binc") == 0) {
            control->black_increment_ms = value;
        } else {
            control->moves_to_go = value;
        }
    }
    return has_wtime && has_btime;
}

int main(int argc, char **argv)
{
    CliState state;
    char *line = NULL;
    size_t capacity = 0;
    bool interactive = isatty(fileno(stdin)) != 0;
    bool quit = false;

    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            usage(stdout);
            return EXIT_OK;
        }
        if (strcmp(argv[i], "--version") == 0) {
            printf("zug-cli %s\n", zug_version_string());
            return EXIT_OK;
        }
        fprintf(stderr, "zug-cli: unknown option '%s'\n", argv[i]);
        return EXIT_USAGE;
    }

    zug_position_startpos(&state.position);
    state.history_count = 0;
    while (!quit) {
        char *tokens[16] = {0};
        size_t token_count = 0;
        char *cursor;

        if (interactive) {
            fputs("zug> ", stdout);
            (void)fflush(stdout);
        }
        if (getline(&line, &capacity, stdin) < 0) {
            break;
        }
        cursor = strtok(line, " \t\r\n");
        while (cursor != NULL && token_count < 16) {
            tokens[token_count++] = cursor;
            cursor = strtok(NULL, " \t\r\n");
        }
        if (token_count == 0) {
            continue;
        }
        if (strcmp(tokens[0], "help") == 0) {
            usage(stdout);
        } else if (strcmp(tokens[0], "version") == 0) {
            printf("zug-cli %s\n", zug_version_string());
        } else if (strcmp(tokens[0], "startpos") == 0 ||
                   strcmp(tokens[0], "new") == 0) {
            zug_position_startpos(&state.position);
            state.history_count = 0;
            puts("ok");
        } else if (strcmp(tokens[0], "fen") == 0 && token_count >= 7) {
            char fen[ZUG_FEN_STRING_SIZE];
            ZugFenError error = ZUG_FEN_OK;

            (void)snprintf(fen, sizeof(fen), "%s %s %s %s %s %s", tokens[1],
                           tokens[2], tokens[3], tokens[4], tokens[5],
                           tokens[6]);
            if (!zug_fen_parse_legal(fen, &state.position, &error)) {
                fprintf(stderr, "zug-cli: invalid FEN: %s\n",
                        zug_fen_error_string(error));
            } else {
                state.history_count = 0;
                puts("ok");
            }
        } else if (strcmp(tokens[0], "position") == 0) {
            print_position(&state);
        } else if (strcmp(tokens[0], "moves") == 0) {
            ZugMove moves[ZUG_MOVE_LIST_MAX];
            size_t count =
                zug_move_gen_legal(&state.position, moves, ZUG_MOVE_LIST_MAX);

            for (size_t i = 0; i < count; ++i) {
                char name[ZUG_MOVE_NAME_SIZE];
                if (zug_move_name(moves[i], name, sizeof(name)) >= 0) {
                    puts(name);
                }
            }
        } else if (strcmp(tokens[0], "play") == 0 && token_count == 2) {
            ZugMove move;
            ZugMoveParseError error;
            ZugUndo undo;

            if (!zug_move_parse(tokens[1], &state.position, &move, &error) ||
                !zug_move_is_legal(&state.position, move)) {
                fprintf(stderr, "zug-cli: illegal move '%s'\n", tokens[1]);
            } else if (!push_history(&state)) {
                fputs("zug-cli: undo history is full\n", stderr);
            } else {
                zug_position_make(&state.position, move, &undo);
                puts("ok");
            }
        } else if (strcmp(tokens[0], "undo") == 0) {
            if (state.history_count == 0) {
                fputs("zug-cli: nothing to undo\n", stderr);
            } else {
                state.position = state.history[--state.history_count];
                puts("ok");
            }
        } else if (strcmp(tokens[0], "hash") == 0) {
            printf("0x%016" PRIx64 "\n", state.position.hash);
        } else if (strcmp(tokens[0], "fenout") == 0) {
            char fen[ZUG_FEN_STRING_SIZE];
            if (zug_fen_format(&state.position, fen, sizeof(fen)) >= 0) {
                puts(fen);
            }
        } else if (strcmp(tokens[0], "go") == 0 && token_count == 3 &&
                   strcmp(tokens[1], "depth") == 0) {
            int depth;
            if (!parse_nonnegative(tokens[2], &depth) || depth < 1 ||
                depth > ZUG_SEARCH_MAX_DEPTH) {
                fputs("zug-cli: invalid depth\n", stderr);
            } else {
                print_search(&state.position, depth, 0);
            }
        } else if (strcmp(tokens[0], "go") == 0 && token_count == 3 &&
                   strcmp(tokens[1], "movetime") == 0) {
            int movetime;
            if (!parse_nonnegative(tokens[2], &movetime) || movetime < 1) {
                fputs("zug-cli: invalid movetime\n", stderr);
            } else {
                print_search(&state.position, 0, movetime);
            }
        } else if (strcmp(tokens[0], "go") == 0 && token_count >= 5 &&
                   strcmp(tokens[1], "wtime") == 0) {
            ZugTimeControl control;
            if (!parse_clock(tokens, token_count, &control)) {
                fputs("zug-cli: invalid clock control\n", stderr);
            } else {
                int64_t budget = zug_time_control_budget_ms(&control);
                print_search(&state.position, 0, budget > 0 ? budget : 1);
            }
        } else if (strcmp(tokens[0], "quit") == 0) {
            quit = true;
        } else {
            fprintf(stderr, "zug-cli: unknown or malformed command '%s'\n",
                    tokens[0]);
        }
    }
    free(line);
    return EXIT_OK;
}
