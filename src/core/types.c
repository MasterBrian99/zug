#include "zug/types.h"

#include <assert.h>
#include <stddef.h>

ZugSquare zug_square_make(ZugFile file, ZugRank rank)
{
    assert(file >= ZUG_FILE_A && file < ZUG_FILE_COUNT);
    assert(rank >= ZUG_RANK_1 && rank < ZUG_RANK_COUNT);
    return (ZugSquare)((int)rank * ZUG_FILE_COUNT + (int)file);
}

ZugFile zug_square_file(ZugSquare square)
{
    assert(square >= ZUG_SQUARE_A1 && square < ZUG_SQUARE_COUNT);
    return (ZugFile)((int)square % ZUG_FILE_COUNT);
}

ZugRank zug_square_rank(ZugSquare square)
{
    assert(square >= ZUG_SQUARE_A1 && square < ZUG_SQUARE_COUNT);
    return (ZugRank)((int)square / ZUG_FILE_COUNT);
}

bool zug_square_is_valid(int square)
{
    return square >= ZUG_SQUARE_A1 && square < ZUG_SQUARE_COUNT;
}

const char *zug_square_name(ZugSquare square)
{
    static const char names[ZUG_SQUARE_COUNT][3] = {
        "a1", "b1", "c1", "d1", "e1", "f1", "g1", "h1", "a2", "b2", "c2",
        "d2", "e2", "f2", "g2", "h2", "a3", "b3", "c3", "d3", "e3", "f3",
        "g3", "h3", "a4", "b4", "c4", "d4", "e4", "f4", "g4", "h4", "a5",
        "b5", "c5", "d5", "e5", "f5", "g5", "h5", "a6", "b6", "c6", "d6",
        "e6", "f6", "g6", "h6", "a7", "b7", "c7", "d7", "e7", "f7", "g7",
        "h7", "a8", "b8", "c8", "d8", "e8", "f8", "g8", "h8",
    };

    if (!zug_square_is_valid(square)) {
        return "?";
    }
    return names[square];
}

ZugSquare zug_square_from_name(const char *name)
{
    if (name == NULL || name[0] < 'a' || name[0] > 'h' || name[1] < '1' ||
        name[1] > '8' || name[2] != '\0') {
        return ZUG_SQUARE_NONE;
    }
    return zug_square_make((ZugFile)(name[0] - 'a'), (ZugRank)(name[1] - '1'));
}

ZugPiece zug_piece_make(ZugColor color, ZugPieceType type)
{
    assert(color >= ZUG_WHITE && color < ZUG_COLOR_COUNT);
    assert(type >= ZUG_PAWN && type < ZUG_PIECE_TYPE_COUNT);
    return (ZugPiece)((int)color * ZUG_PIECE_TYPE_COUNT + (int)type);
}

ZugColor zug_piece_color(ZugPiece piece)
{
    assert(piece >= ZUG_WHITE_PAWN && piece < ZUG_PIECE_COUNT);
    return (ZugColor)((int)piece / ZUG_PIECE_TYPE_COUNT);
}

ZugPieceType zug_piece_type(ZugPiece piece)
{
    assert(piece >= ZUG_WHITE_PAWN && piece < ZUG_PIECE_COUNT);
    return (ZugPieceType)((int)piece % ZUG_PIECE_TYPE_COUNT);
}

char zug_color_char(ZugColor color)
{
    static const char chars[ZUG_COLOR_COUNT] = {'w', 'b'};

    if (color < ZUG_WHITE || color >= ZUG_COLOR_COUNT) {
        return '?';
    }
    return chars[color];
}

ZugColor zug_color_from_char(char c)
{
    if (c == 'w') {
        return ZUG_WHITE;
    }
    if (c == 'b') {
        return ZUG_BLACK;
    }
    return ZUG_COLOR_NONE;
}

const char *zug_color_name(ZugColor color)
{
    static const char names[ZUG_COLOR_COUNT][6] = {"white", "black"};

    if (color < ZUG_WHITE || color >= ZUG_COLOR_COUNT) {
        return "?";
    }
    return names[color];
}

char zug_piece_type_char(ZugPieceType type)
{
    static const char chars[ZUG_PIECE_TYPE_COUNT] = {
        'p', 'n', 'b', 'r', 'q', 'k',
    };

    if (type < ZUG_PAWN || type >= ZUG_PIECE_TYPE_COUNT) {
        return '?';
    }
    return chars[type];
}

ZugPieceType zug_piece_type_from_char(char c)
{
    static const char chars[ZUG_PIECE_TYPE_COUNT] = {
        'p', 'n', 'b', 'r', 'q', 'k',
    };

    for (int type = ZUG_PAWN; type < ZUG_PIECE_TYPE_COUNT; ++type) {
        if (chars[type] == c) {
            return (ZugPieceType)type;
        }
    }
    return ZUG_PIECE_TYPE_NONE;
}

const char *zug_piece_type_name(ZugPieceType type)
{
    static const char names[ZUG_PIECE_TYPE_COUNT][8] = {
        "pawn", "knight", "bishop", "rook", "queen", "king",
    };

    if (type < ZUG_PAWN || type >= ZUG_PIECE_TYPE_COUNT) {
        return "?";
    }
    return names[type];
}

char zug_piece_char(ZugPiece piece)
{
    static const char chars[ZUG_PIECE_COUNT] = {
        'P', 'N', 'B', 'R', 'Q', 'K', 'p', 'n', 'b', 'r', 'q', 'k',
    };

    if (piece < ZUG_WHITE_PAWN || piece >= ZUG_PIECE_COUNT) {
        return '?';
    }
    return chars[piece];
}

ZugPiece zug_piece_from_char(char c)
{
    static const char chars[ZUG_PIECE_COUNT] = {
        'P', 'N', 'B', 'R', 'Q', 'K', 'p', 'n', 'b', 'r', 'q', 'k',
    };

    for (int piece = ZUG_WHITE_PAWN; piece < ZUG_PIECE_COUNT; ++piece) {
        if (chars[piece] == c) {
            return (ZugPiece)piece;
        }
    }
    return ZUG_PIECE_NONE;
}
