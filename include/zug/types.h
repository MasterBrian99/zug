#ifndef ZUG_TYPES_H
#define ZUG_TYPES_H

/*
 * Fundamental chess types: colors, piece types, colored pieces, files,
 * ranks, and squares, plus bounded conversion helpers.
 *
 * Square mapping (fixed decision): little-endian
 * rank-file mapping with
 *
 *     square = rank * 8 + file
 *
 * where file a = 0 .. h = 7 and rank 1 = 0 .. 8 = 7. Therefore
 * a1 = 0, b1 = 1, ..., h1 = 7, a2 = 8, ..., h8 = 63.
 */

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    ZUG_WHITE = 0,
    ZUG_BLACK = 1,
    ZUG_COLOR_COUNT = 2,
    ZUG_COLOR_NONE = -1
} ZugColor;

typedef enum {
    ZUG_PAWN = 0,
    ZUG_KNIGHT = 1,
    ZUG_BISHOP = 2,
    ZUG_ROOK = 3,
    ZUG_QUEEN = 4,
    ZUG_KING = 5,
    ZUG_PIECE_TYPE_COUNT = 6,
    ZUG_PIECE_TYPE_NONE = -1
} ZugPieceType;

/*
 * Colored piece. Encoding: piece = color * ZUG_PIECE_TYPE_COUNT + type,
 * so white pieces are 0..5 (white pawn .. white king) and black pieces
 * are 6..11 (black pawn .. black king). The position mailbox stores
 * ZugPiece values.
 */
typedef enum {
    ZUG_WHITE_PAWN = 0,
    ZUG_WHITE_KNIGHT = 1,
    ZUG_WHITE_BISHOP = 2,
    ZUG_WHITE_ROOK = 3,
    ZUG_WHITE_QUEEN = 4,
    ZUG_WHITE_KING = 5,
    ZUG_BLACK_PAWN = 6,
    ZUG_BLACK_KNIGHT = 7,
    ZUG_BLACK_BISHOP = 8,
    ZUG_BLACK_ROOK = 9,
    ZUG_BLACK_QUEEN = 10,
    ZUG_BLACK_KING = 11,
    ZUG_PIECE_COUNT = 12,
    ZUG_PIECE_NONE = -1
} ZugPiece;

typedef enum {
    ZUG_FILE_A = 0,
    ZUG_FILE_B = 1,
    ZUG_FILE_C = 2,
    ZUG_FILE_D = 3,
    ZUG_FILE_E = 4,
    ZUG_FILE_F = 5,
    ZUG_FILE_G = 6,
    ZUG_FILE_H = 7,
    ZUG_FILE_COUNT = 8,
    ZUG_FILE_NONE = -1
} ZugFile;

typedef enum {
    ZUG_RANK_1 = 0,
    ZUG_RANK_2 = 1,
    ZUG_RANK_3 = 2,
    ZUG_RANK_4 = 3,
    ZUG_RANK_5 = 4,
    ZUG_RANK_6 = 5,
    ZUG_RANK_7 = 6,
    ZUG_RANK_8 = 7,
    ZUG_RANK_COUNT = 8,
    ZUG_RANK_NONE = -1
} ZugRank;

typedef enum {
    ZUG_SQUARE_A1 = 0,
    ZUG_SQUARE_B1 = 1,
    ZUG_SQUARE_C1 = 2,
    ZUG_SQUARE_D1 = 3,
    ZUG_SQUARE_E1 = 4,
    ZUG_SQUARE_F1 = 5,
    ZUG_SQUARE_G1 = 6,
    ZUG_SQUARE_H1 = 7,
    ZUG_SQUARE_A2 = 8,
    ZUG_SQUARE_B2 = 9,
    ZUG_SQUARE_C2 = 10,
    ZUG_SQUARE_D2 = 11,
    ZUG_SQUARE_E2 = 12,
    ZUG_SQUARE_F2 = 13,
    ZUG_SQUARE_G2 = 14,
    ZUG_SQUARE_H2 = 15,
    ZUG_SQUARE_A3 = 16,
    ZUG_SQUARE_B3 = 17,
    ZUG_SQUARE_C3 = 18,
    ZUG_SQUARE_D3 = 19,
    ZUG_SQUARE_E3 = 20,
    ZUG_SQUARE_F3 = 21,
    ZUG_SQUARE_G3 = 22,
    ZUG_SQUARE_H3 = 23,
    ZUG_SQUARE_A4 = 24,
    ZUG_SQUARE_B4 = 25,
    ZUG_SQUARE_C4 = 26,
    ZUG_SQUARE_D4 = 27,
    ZUG_SQUARE_E4 = 28,
    ZUG_SQUARE_F4 = 29,
    ZUG_SQUARE_G4 = 30,
    ZUG_SQUARE_H4 = 31,
    ZUG_SQUARE_A5 = 32,
    ZUG_SQUARE_B5 = 33,
    ZUG_SQUARE_C5 = 34,
    ZUG_SQUARE_D5 = 35,
    ZUG_SQUARE_E5 = 36,
    ZUG_SQUARE_F5 = 37,
    ZUG_SQUARE_G5 = 38,
    ZUG_SQUARE_H5 = 39,
    ZUG_SQUARE_A6 = 40,
    ZUG_SQUARE_B6 = 41,
    ZUG_SQUARE_C6 = 42,
    ZUG_SQUARE_D6 = 43,
    ZUG_SQUARE_E6 = 44,
    ZUG_SQUARE_F6 = 45,
    ZUG_SQUARE_G6 = 46,
    ZUG_SQUARE_H6 = 47,
    ZUG_SQUARE_A7 = 48,
    ZUG_SQUARE_B7 = 49,
    ZUG_SQUARE_C7 = 50,
    ZUG_SQUARE_D7 = 51,
    ZUG_SQUARE_E7 = 52,
    ZUG_SQUARE_F7 = 53,
    ZUG_SQUARE_G7 = 54,
    ZUG_SQUARE_H7 = 55,
    ZUG_SQUARE_A8 = 56,
    ZUG_SQUARE_B8 = 57,
    ZUG_SQUARE_C8 = 58,
    ZUG_SQUARE_D8 = 59,
    ZUG_SQUARE_E8 = 60,
    ZUG_SQUARE_F8 = 61,
    ZUG_SQUARE_G8 = 62,
    ZUG_SQUARE_H8 = 63,
    ZUG_SQUARE_COUNT = 64,
    ZUG_SQUARE_NONE = -1
} ZugSquare;

/* Square construction and decomposition (square = rank * 8 + file). */
ZugSquare zug_square_make(ZugFile file, ZugRank rank);
ZugFile zug_square_file(ZugSquare square);
ZugRank zug_square_rank(ZugSquare square);

/* Accepts raw values; true only for 0..63. */
bool zug_square_is_valid(int square);

/* "a1" .. "h8"; returns "?" for out-of-range values. */
const char *zug_square_name(ZugSquare square);

/* Parses "a1" .. "h8" (exactly two characters); otherwise
 * ZUG_SQUARE_NONE. NULL is rejected. */
ZugSquare zug_square_from_name(const char *name);

/* piece = color * ZUG_PIECE_TYPE_COUNT + type. */
ZugPiece zug_piece_make(ZugColor color, ZugPieceType type);
ZugColor zug_piece_color(ZugPiece piece);
ZugPieceType zug_piece_type(ZugPiece piece);

/* 'w' or 'b'; returns '?' for invalid colors. */
char zug_color_char(ZugColor color);

/* Accepts 'w' and 'b'; otherwise ZUG_COLOR_NONE. */
ZugColor zug_color_from_char(char c);

/* "white" or "black"; returns "?" for invalid colors. */
const char *zug_color_name(ZugColor color);

/* 'p', 'n', 'b', 'r', 'q', or 'k'; returns '?' for invalid types. */
char zug_piece_type_char(ZugPieceType type);

/* Accepts lowercase 'p', 'n', 'b', 'r', 'q', 'k' (FEN piece letters);
 * otherwise ZUG_PIECE_TYPE_NONE. */
ZugPieceType zug_piece_type_from_char(char c);

/* "pawn" .. "king"; returns "?" for invalid types. */
const char *zug_piece_type_name(ZugPieceType type);

/* Uppercase for white (PNBRQK), lowercase for black (pnbrqk);
 * returns '?' for invalid pieces. */
char zug_piece_char(ZugPiece piece);

/* Accepts 'P', 'N', 'B', 'R', 'Q', 'K', 'p', 'n', 'b', 'r', 'q', 'k';
 * otherwise ZUG_PIECE_NONE. */
ZugPiece zug_piece_from_char(char c);

#ifdef __cplusplus
}
#endif

#endif
