#include <inttypes.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "zug/attacks.h"
#include "zug/bitboard.h"
#include "zug/fen.h"
#include "zug/format.h"
#include "zug/hash.h"
#include "zug/legal.h"
#include "zug/move.h"
#include "zug/movegen.h"
#include "zug/position.h"
#include "zug/types.h"
#include "zug/version.h"

enum {
    ZUG_EXIT_OK = 0,
    ZUG_EXIT_RUNTIME = 1,
    ZUG_EXIT_USAGE = 2,
    ZUG_EXIT_INVALID_FEN = 3,
    ZUG_EXIT_ILLEGAL_MOVE = 4,
    ZUG_EXIT_VALIDATION_FAILED = 5,
};

static void print_usage(FILE *stream)
{
    fputs("Usage: zug-dump (--startpos | --fen <FEN>) [OPTION]\n"
          "\n"
          "Inspect a chess position.\n"
          "\n"
          "Position source (exactly one required):\n"
          "      --startpos     Load the standard starting position\n"
          "      --fen <FEN>    Load the position from a FEN string\n"
          "\n"
          "Options:\n"
          "      --attacks <SQUARE>\n"
          "                     Also print the attack set of the piece\n"
          "                     standing on <SQUARE>\n"
          "      --bitboards    Also print piece and color bitboards\n"
          "      --move <MOVE>  Apply one UCI move to the loaded\n"
          "                     position before rendering\n"
          "      --legal-moves  Print the legal move list of the\n"
          "                     loaded position\n"
          "      --hash         Print the Zobrist hash of the loaded\n"
          "                     position\n"
          "      --moves        Print the pseudo-legal move list of\n"
          "                     the loaded position\n"
          "      --print-fen    Print the canonical FEN of the loaded\n"
          "                     position\n"
          "      --validate     Check internal consistency and report\n"
          "                     the result\n"
          "  -h, --help         Show this help and exit\n"
          "      --version      Show version and exit\n"
          "\n"
          "Exit codes:\n"
          "  0  success\n"
          "  1  runtime failure\n"
          "  2  invalid command-line arguments\n"
          "  3  invalid FEN\n"
          "  4  well-formed move the position does not allow\n"
          "  5  validation requested and the position failed\n"
          "     validation\n",
          stream);
}

static int print_hex_line(const char *name, ZugBitboard bb)
{
    if (printf("  %-8s 0x%016" PRIx64 "\n", name, bb) < 0) {
        return -1;
    }
    return 0;
}

static int print_grid(const char *name, ZugBitboard bb)
{
    char grid[ZUG_BOARD_STRING_SIZE];

    if (zug_format_bitboard(bb, grid, sizeof(grid)) < 0) {
        fprintf(stderr, "zug-dump: failed to render bitboard '%s'\n", name);
        return -1;
    }
    if (printf("\n%s:\n%s", name, grid) < 0) {
        return -1;
    }
    return 0;
}

static int dump_bitboards(const ZugPosition *pos)
{
    static const char *const color_names[ZUG_COLOR_COUNT] = {"white", "black"};
    static const char *const type_names[ZUG_PIECE_TYPE_COUNT] = {
        "pawn", "knight", "bishop", "rook", "queen", "king",
    };

    fputs("\nBitboards:\n", stdout);
    for (int color = 0; color < ZUG_COLOR_COUNT; ++color) {
        if (print_hex_line(color_names[color], pos->colors[color]) < 0) {
            return -1;
        }
    }
    if (print_hex_line("occupied", pos->occupancy) < 0) {
        return -1;
    }
    for (int type = 0; type < ZUG_PIECE_TYPE_COUNT; ++type) {
        if (print_hex_line(type_names[type], pos->pieces[type]) < 0) {
            return -1;
        }
    }

    for (int color = 0; color < ZUG_COLOR_COUNT; ++color) {
        if (print_grid(color_names[color], pos->colors[color]) < 0) {
            return -1;
        }
    }
    if (print_grid("occupied", pos->occupancy) < 0) {
        return -1;
    }
    for (int type = 0; type < ZUG_PIECE_TYPE_COUNT; ++type) {
        if (print_grid(type_names[type], pos->pieces[type]) < 0) {
            return -1;
        }
    }
    return 0;
}

static int dump_attacks(const ZugPosition *pos, ZugSquare square)
{
    ZugPiece piece = pos->mailbox[square];
    ZugBitboard attacks;
    char grid[ZUG_BOARD_STRING_SIZE];

    attacks = zug_attacks_piece(piece, square, pos->occupancy);

    if (printf("\nAttacks: %s %s %s\n", zug_color_name(zug_piece_color(piece)),
               zug_piece_type_name(zug_piece_type(piece)),
               zug_square_name(square)) < 0) {
        return -1;
    }
    if (printf("  attacks 0x%016" PRIx64 "\n", attacks) < 0) {
        return -1;
    }
    if (zug_format_bitboard(attacks, grid, sizeof(grid)) < 0) {
        fputs("zug-dump: failed to render the attack bitboard\n", stderr);
        return -1;
    }
    if (printf("%s", grid) < 0) {
        return -1;
    }
    return 0;
}

int main(int argc, char **argv)
{
    bool want_startpos = false;
    bool want_bitboards = false;
    bool want_validate = false;
    bool want_print_fen = false;
    bool want_attacks = false;
    bool want_move = false;
    bool want_moves = false;
    bool want_legal_moves = false;
    bool want_hash = false;
    ZugSquare attacks_square = ZUG_SQUARE_NONE;
    const char *fen_string = NULL;
    const char *move_string = NULL;
    int source_count = 0;
    ZugPosition pos;
    char board[ZUG_BOARD_STRING_SIZE];
    char status[ZUG_STATUS_STRING_SIZE];

    if (argc == 1) {
        fputs("zug-dump: no position specified (use --startpos or --fen)\n"
              "zug-dump: try 'zug-dump --help'\n",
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
            if (printf("zug-dump %s\n", zug_version_string()) < 0) {
                return ZUG_EXIT_RUNTIME;
            }
            return ZUG_EXIT_OK;
        }
        if (strcmp(arg, "--startpos") == 0) {
            want_startpos = true;
            ++source_count;
        } else if (strcmp(arg, "--fen") == 0) {
            if (i + 1 >= argc) {
                fputs("zug-dump: --fen requires a FEN string argument\n"
                      "zug-dump: try 'zug-dump --help'\n",
                      stderr);
                return ZUG_EXIT_USAGE;
            }
            fen_string = argv[++i];
            ++source_count;
        } else if (strcmp(arg, "--bitboards") == 0) {
            want_bitboards = true;
        } else if (strcmp(arg, "--print-fen") == 0) {
            want_print_fen = true;
        } else if (strcmp(arg, "--validate") == 0) {
            want_validate = true;
        } else if (strcmp(arg, "--attacks") == 0) {
            if (want_attacks) {
                fputs("zug-dump: --attacks may be given at most once\n"
                      "zug-dump: try 'zug-dump --help'\n",
                      stderr);
                return ZUG_EXIT_USAGE;
            }
            if (i + 1 >= argc) {
                fputs("zug-dump: --attacks requires a square argument\n"
                      "zug-dump: try 'zug-dump --help'\n",
                      stderr);
                return ZUG_EXIT_USAGE;
            }
            attacks_square = zug_square_from_name(argv[++i]);
            if (attacks_square == ZUG_SQUARE_NONE) {
                fprintf(stderr,
                        "zug-dump: invalid square '%s' for --attacks "
                        "(expected a1..h8)\n",
                        argv[i]);
                fputs("zug-dump: try 'zug-dump --help'\n", stderr);
                return ZUG_EXIT_USAGE;
            }
            want_attacks = true;
        } else if (strcmp(arg, "--move") == 0) {
            if (want_move) {
                fputs("zug-dump: --move may be given at most once\n"
                      "zug-dump: try 'zug-dump --help'\n",
                      stderr);
                return ZUG_EXIT_USAGE;
            }
            if (i + 1 >= argc) {
                fputs("zug-dump: --move requires a move argument\n"
                      "zug-dump: try 'zug-dump --help'\n",
                      stderr);
                return ZUG_EXIT_USAGE;
            }
            move_string = argv[++i];
            want_move = true;
        } else if (strcmp(arg, "--moves") == 0) {
            if (want_moves) {
                fputs("zug-dump: --moves may be given at most once\n"
                      "zug-dump: try 'zug-dump --help'\n",
                      stderr);
                return ZUG_EXIT_USAGE;
            }
            want_moves = true;
        } else if (strcmp(arg, "--legal-moves") == 0) {
            if (want_legal_moves) {
                fputs("zug-dump: --legal-moves may be given at most once\n"
                      "zug-dump: try 'zug-dump --help'\n",
                      stderr);
                return ZUG_EXIT_USAGE;
            }
            want_legal_moves = true;
        } else if (strcmp(arg, "--hash") == 0) {
            if (want_hash) {
                fputs("zug-dump: --hash may be given at most once\n"
                      "zug-dump: try 'zug-dump --help'\n",
                      stderr);
                return ZUG_EXIT_USAGE;
            }
            want_hash = true;
        } else {
            fprintf(stderr, "zug-dump: unknown option '%s'\n", arg);
            fputs("zug-dump: try 'zug-dump --help'\n", stderr);
            return ZUG_EXIT_USAGE;
        }
    }

    if (source_count == 0) {
        fputs("zug-dump: no position specified (use --startpos or --fen)\n"
              "zug-dump: try 'zug-dump --help'\n",
              stderr);
        return ZUG_EXIT_USAGE;
    }
    if (source_count > 1) {
        fputs("zug-dump: conflicting position sources\n"
              "zug-dump: use exactly one of --startpos or --fen <FEN>\n"
              "zug-dump: try 'zug-dump --help'\n",
              stderr);
        return ZUG_EXIT_USAGE;
    }

    if (want_startpos) {
        zug_position_startpos(&pos);
    } else {
        ZugFenError fen_error = ZUG_FEN_OK;

        if (!zug_fen_parse(fen_string, &pos, &fen_error)) {
            fprintf(stderr, "zug-dump: invalid FEN: %s\n",
                    zug_fen_error_string(fen_error));
            return ZUG_EXIT_INVALID_FEN;
        }
    }

    if (want_move) {
        ZugMove move = ZUG_MOVE_NONE;
        ZugMoveParseError move_error = ZUG_MOVE_PARSE_OK;
        ZugUndo undo;

        if (!zug_move_parse(move_string, &pos, &move, &move_error)) {
            if (move_error == ZUG_MOVE_PARSE_ERR_SYNTAX) {
                fprintf(stderr, "zug-dump: malformed move '%s'\n", move_string);
                fputs("zug-dump: try 'zug-dump --help'\n", stderr);
                return ZUG_EXIT_USAGE;
            }
            fprintf(stderr,
                    "zug-dump: illegal move '%s' in the loaded "
                    "position\n",
                    move_string);
            return ZUG_EXIT_ILLEGAL_MOVE;
        }
        zug_position_make(&pos, move, &undo);
    }

    if (want_attacks && pos.mailbox[attacks_square] == ZUG_PIECE_NONE) {
        fprintf(stderr,
                "zug-dump: square %s is empty; --attacks needs a "
                "square with a piece\n",
                zug_square_name(attacks_square));
        return ZUG_EXIT_USAGE;
    }

    if (zug_format_board(&pos, board, sizeof(board)) < 0) {
        fputs("zug-dump: failed to render the board\n", stderr);
        return ZUG_EXIT_RUNTIME;
    }
    if (printf("%s\n", board) < 0) {
        return ZUG_EXIT_RUNTIME;
    }

    if (zug_format_status(&pos, status, sizeof(status)) < 0) {
        fputs("zug-dump: failed to render the status block\n", stderr);
        return ZUG_EXIT_RUNTIME;
    }
    if (printf("%s", status) < 0) {
        return ZUG_EXIT_RUNTIME;
    }

    if (want_bitboards && dump_bitboards(&pos) < 0) {
        return ZUG_EXIT_RUNTIME;
    }

    if (want_print_fen) {
        char fen[ZUG_FEN_STRING_SIZE];

        if (zug_fen_format(&pos, fen, sizeof(fen)) < 0) {
            fputs("zug-dump: failed to render the FEN\n", stderr);
            return ZUG_EXIT_RUNTIME;
        }
        if (printf("%s\n", fen) < 0) {
            return ZUG_EXIT_RUNTIME;
        }
    }

    if (want_attacks && dump_attacks(&pos, attacks_square) < 0) {
        return ZUG_EXIT_RUNTIME;
    }

    if (want_moves) {
        ZugMove moves[ZUG_MOVE_LIST_MAX];
        size_t move_count = zug_move_gen(&pos, moves, ZUG_MOVE_LIST_MAX);

        if (printf("Moves: %zu\n", move_count) < 0) {
            return ZUG_EXIT_RUNTIME;
        }
        for (size_t i = 0; i < move_count; ++i) {
            char name[ZUG_MOVE_NAME_SIZE];

            if (zug_move_name(moves[i], name, sizeof(name)) < 0) {
                fputs("zug-dump: failed to render a move name\n", stderr);
                return ZUG_EXIT_RUNTIME;
            }
            if (printf("%s\n", name) < 0) {
                return ZUG_EXIT_RUNTIME;
            }
        }
    }

    if (want_legal_moves) {
        ZugMove moves[ZUG_MOVE_LIST_MAX];
        size_t move_count = zug_move_gen_legal(&pos, moves, ZUG_MOVE_LIST_MAX);

        if (printf("Legal moves: %zu\n", move_count) < 0) {
            return ZUG_EXIT_RUNTIME;
        }
        for (size_t i = 0; i < move_count; ++i) {
            char name[ZUG_MOVE_NAME_SIZE];

            if (zug_move_name(moves[i], name, sizeof(name)) < 0) {
                fputs("zug-dump: failed to render a move name\n", stderr);
                return ZUG_EXIT_RUNTIME;
            }
            if (printf("%s\n", name) < 0) {
                return ZUG_EXIT_RUNTIME;
            }
        }
    }

    if (want_hash) {
        uint64_t hash = zug_position_hash(&pos);

        if (printf("Hash: 0x%016" PRIx64 "\n", hash) < 0) {
            return ZUG_EXIT_RUNTIME;
        }
    }

    if (want_validate) {
        bool valid = zug_position_is_valid(&pos);

        if (printf("\nValidation: %s\n", valid ? "OK" : "FAILED") < 0) {
            return ZUG_EXIT_RUNTIME;
        }
        if (!valid) {
            return ZUG_EXIT_VALIDATION_FAILED;
        }
    }

    return ZUG_EXIT_OK;
}
