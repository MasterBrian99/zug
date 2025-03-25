#include <inttypes.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "zug/fen.h"
#include "zug/hash.h"
#include "zug/legal.h"
#include "zug/move.h"
#include "zug/repetition.h"
#include "zug/version.h"

enum {
    EXIT_OK = 0,
    EXIT_RUNTIME = 1,
    EXIT_USAGE = 2,
    EXIT_FEN = 3,
    EXIT_MOVE = 4,
    EXIT_EXPECTATION = 5,
    INPUT_SIZE = 65536
};

static void usage(FILE *stream)
{
    fputs("Usage: zug-replay (--startpos | --fen <FEN>) "
          "(--moves <FILE> | --stdin | --move <MOVE>...) [OPTION]\n\n"
          "Replay a legal whitespace-separated UCI move sequence.\n\n"
          "Options:\n"
          "      --expect-fen <FEN>  Require the final canonical FEN\n"
          "      --expect-hash <HEX> Require the final Zobrist hash\n"
          "      --final-only        Print only final state lines\n"
          "  -h, --help              Show this help and exit\n"
          "      --version           Show version and exit\n\n"
          "Input comments begin with # and continue to the end of the line.\n"
          "SAN is not accepted; moves must use UCI long algebraic notation.\n",
          stream);
}

static int read_stream(FILE *stream, char *buffer, size_t capacity)
{
    size_t length = fread(buffer, 1, capacity - 1, stream);

    if (ferror(stream) != 0) {
        return -1;
    }
    buffer[length] = '\0';
    if (!feof(stream)) {
        return -2;
    }
    return (int)length;
}

static size_t collect_tokens(char *buffer, char *tokens[], size_t max_tokens)
{
    size_t count = 0;
    bool comment = false;
    char *cursor = buffer;

    while (*cursor != '\0') {
        if (comment) {
            if (*cursor == '\n') {
                comment = false;
            } else {
                *cursor = ' ';
            }
            ++cursor;
            continue;
        }
        if (*cursor == '#') {
            *cursor = ' ';
            comment = true;
            ++cursor;
            continue;
        }
        if (*cursor == ' ' || *cursor == '\t' || *cursor == '\n' ||
            *cursor == '\r') {
            *cursor = '\0';
            ++cursor;
            continue;
        }
        if ((cursor == buffer || cursor[-1] == '\0') && count < max_tokens) {
            tokens[count++] = cursor;
        }
        ++cursor;
    }
    return count;
}

static bool parse_hash(const char *text, uint64_t *hash)
{
    char *end;
    const char *value = text;

    if (strncmp(value, "0x", 2) == 0 || strncmp(value, "0X", 2) == 0) {
        value += 2;
    }
    if (*value == '\0') {
        return false;
    }
    *hash = strtoull(value, &end, 16);
    return *end == '\0';
}

static int print_state(size_t ply, const char *move, const ZugPosition *pos,
                       bool final_only)
{
    char fen[ZUG_FEN_STRING_SIZE];

    if (zug_fen_format(pos, fen, sizeof(fen)) < 0) {
        fputs("zug-replay: failed to format FEN\n", stderr);
        return -1;
    }
    if (!final_only) {
        if (printf("ply %zu move %s fen %s hash 0x%016" PRIx64 "\n", ply, move,
                   fen, pos->hash) < 0) {
            return -1;
        }
    }
    return 0;
}

int main(int argc, char **argv)
{
    const char *fen_text = NULL;
    const char *moves_file = NULL;
    const char *expected_fen = NULL;
    const char *expected_hash_text = NULL;
    char move_args[ZUG_HISTORY_MAX][ZUG_MOVE_NAME_SIZE];
    char input[INPUT_SIZE];
    char *tokens[ZUG_HISTORY_MAX];
    ZugPosition position;
    ZugHistory history;
    uint64_t expected_hash = 0;
    size_t move_arg_count = 0;
    size_t source_count = 0;
    size_t input_source_count = 0;
    bool startpos = false;
    bool stdin_source = false;
    bool final_only = false;
    int input_length = 0;
    FILE *stream = stdin;

    for (int i = 1; i < argc; ++i) {
        const char *arg = argv[i];

        if (strcmp(arg, "-h") == 0 || strcmp(arg, "--help") == 0) {
            usage(stdout);
            return EXIT_OK;
        }
        if (strcmp(arg, "--version") == 0) {
            printf("zug-replay %s\n", zug_version_string());
            return EXIT_OK;
        }
        if (strcmp(arg, "--startpos") == 0) {
            startpos = true;
            ++source_count;
        } else if (strcmp(arg, "--fen") == 0 && i + 1 < argc) {
            fen_text = argv[++i];
            ++source_count;
        } else if (strcmp(arg, "--moves") == 0 && i + 1 < argc) {
            moves_file = argv[++i];
            ++input_source_count;
        } else if (strcmp(arg, "--stdin") == 0) {
            stdin_source = true;
            ++input_source_count;
        } else if (strcmp(arg, "--move") == 0 && i + 1 < argc) {
            if (input_source_count != 0 && move_arg_count == 0) {
                fputs("zug-replay: conflicting move sources\n", stderr);
                return EXIT_USAGE;
            }
            if (move_arg_count >= ZUG_HISTORY_MAX ||
                strlen(argv[i + 1]) >= ZUG_MOVE_NAME_SIZE) {
                fputs("zug-replay: too many or long --move values\n", stderr);
                return EXIT_USAGE;
            }
            (void)snprintf(move_args[move_arg_count], ZUG_MOVE_NAME_SIZE, "%s",
                           argv[++i]);
            ++move_arg_count;
            input_source_count = 1;
        } else if (strcmp(arg, "--expect-fen") == 0 && i + 1 < argc) {
            expected_fen = argv[++i];
        } else if (strcmp(arg, "--expect-hash") == 0 && i + 1 < argc) {
            expected_hash_text = argv[++i];
        } else if (strcmp(arg, "--final-only") == 0) {
            final_only = true;
        } else {
            fprintf(stderr,
                    "zug-replay: invalid option or missing value '%s'\n", arg);
            return EXIT_USAGE;
        }
    }

    if (source_count != 1 || input_source_count != 1) {
        fputs("zug-replay: exactly one position and move source are required\n",
              stderr);
        return EXIT_USAGE;
    }
    if (expected_hash_text != NULL &&
        !parse_hash(expected_hash_text, &expected_hash)) {
        fputs("zug-replay: invalid expected hash\n", stderr);
        return EXIT_USAGE;
    }
    if (startpos) {
        zug_position_startpos(&position);
    } else {
        ZugFenError error = ZUG_FEN_OK;

        if (!zug_fen_parse_legal(fen_text, &position, &error)) {
            fprintf(stderr, "zug-replay: invalid FEN: %s\n",
                    zug_fen_error_string(error));
            return EXIT_FEN;
        }
    }
    zug_history_init(&history, position.hash);

    if (moves_file != NULL) {
        stream = fopen(moves_file, "rb");
        if (stream == NULL) {
            fprintf(stderr, "zug-replay: cannot open moves file '%s'\n",
                    moves_file);
            return EXIT_RUNTIME;
        }
    } else if (stdin_source) {
        stream = stdin;
    }
    if (move_arg_count == 0) {
        input_length = read_stream(stream, input, sizeof(input));
        if (moves_file != NULL) {
            (void)fclose(stream);
        }
        if (input_length < 0) {
            fputs(input_length == -2 ? "zug-replay: move input is too large\n"
                                     : "zug-replay: failed to read moves\n",
                  stderr);
            return input_length == -2 ? EXIT_USAGE : EXIT_RUNTIME;
        }
    }

    if (move_arg_count > 0) {
        for (size_t i = 0; i < move_arg_count; ++i) {
            tokens[i] = move_args[i];
        }
        input_source_count = move_arg_count;
    } else {
        input_source_count = collect_tokens(input, tokens, ZUG_HISTORY_MAX);
        if (input_source_count >= ZUG_HISTORY_MAX &&
            input[sizeof(input) - 2] != '\0') {
            fputs("zug-replay: too many moves\n", stderr);
            return EXIT_USAGE;
        }
    }

    for (size_t i = 0; i < input_source_count; ++i) {
        ZugMove move;
        ZugMoveParseError move_error;
        ZugUndo undo;
        char move_name[ZUG_MOVE_NAME_SIZE];

        if (!zug_move_parse(tokens[i], &position, &move, &move_error) ||
            !zug_move_is_legal(&position, move)) {
            fprintf(stderr, "zug-replay: illegal move at ply %zu: %s\n", i + 1,
                    tokens[i]);
            return move_error == ZUG_MOVE_PARSE_ERR_SYNTAX ? EXIT_USAGE
                                                           : EXIT_MOVE;
        }
        if (zug_move_name(move, move_name, sizeof(move_name)) < 0) {
            fputs("zug-replay: failed to format move\n", stderr);
            return EXIT_RUNTIME;
        }
        zug_position_make(&position, move, &undo);
        if (!zug_history_push(&history, position.hash) ||
            position.hash != zug_position_hash(&position) ||
            !zug_position_is_valid(&position)) {
            fputs("zug-replay: state or hash verification failed\n", stderr);
            return EXIT_RUNTIME;
        }
        if (print_state(i + 1, move_name, &position, final_only) < 0) {
            return EXIT_RUNTIME;
        }
    }

    {
        char fen[ZUG_FEN_STRING_SIZE];

        if (zug_fen_format(&position, fen, sizeof(fen)) < 0) {
            fputs("zug-replay: failed to format final FEN\n", stderr);
            return EXIT_RUNTIME;
        }
        if (expected_fen != NULL && strcmp(expected_fen, fen) != 0) {
            fprintf(stderr, "zug-replay: expected FEN '%s', got '%s'\n",
                    expected_fen, fen);
            return EXIT_EXPECTATION;
        }
        if (expected_hash_text != NULL && expected_hash != position.hash) {
            fprintf(stderr,
                    "zug-replay: expected hash 0x%016" PRIx64
                    ", got 0x%016" PRIx64 "\n",
                    expected_hash, position.hash);
            return EXIT_EXPECTATION;
        }
        printf("final fen %s\nfinal hash 0x%016" PRIx64 "\n", fen,
               position.hash);
    }
    return EXIT_OK;
}
