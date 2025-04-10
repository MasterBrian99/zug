#!/usr/bin/env python3
"""Perft reference implementation used to cross-check the C perft counter
during development.

This is deliberately a simple, readable brute-force implementation: full
move generation from the FEN, king-safety legality filtering, castling and
en passant handling, and a plain depth recursion. It is far too slow for
deep counts and exists only as an independent oracle for shallow
cross-checks (depth <= 4 on startpos, depth <= 3 on Kiwipete).

Usage:
    ./tools/perft_reference.py [FEN] DEPTH

    FEN   optional starting position (default: startpos)
    DEPTH required, 0..6
"""

import sys

PAWN, KNIGHT, BISHOP, ROOK, QUEEN, KING = range(6)

WHITE = 8
BLACK = 16
PIECE_LOOKUP = {
    "P": PAWN | WHITE, "N": KNIGHT | WHITE, "B": BISHOP | WHITE,
    "R": ROOK | WHITE, "Q": QUEEN | WHITE, "K": KING | WHITE,
    "p": PAWN | BLACK, "n": KNIGHT | BLACK, "b": BISHOP | BLACK,
    "r": ROOK | BLACK, "q": QUEEN | BLACK, "k": KING | BLACK,
}

KNIGHT_OFFSETS = [(1, 2), (2, 1), (2, -1), (1, -2), (-1, -2), (-2, -1), (-2, 1), (-1, 2)]
KING_OFFSETS = [(1, 0), (1, 1), (0, 1), (-1, 1), (-1, 0), (-1, -1), (0, -1), (1, -1)]
ROOK_OFFSETS = [(1, 0), (-1, 0), (0, 1), (0, -1)]
BISHOP_OFFSETS = [(1, 1), (1, -1), (-1, 1), (-1, -1)]

CASTLING = {"K": 1, "Q": 2, "k": 4, "q": 8}


def parse_fen(fen):
    board = [None] * 64
    placement, side, castling, ep, _half, _full = fen.split()
    rank = 7
    for token in placement.split("/"):
        file_ = 0
        for ch in token:
            if ch.isdigit():
                file_ += int(ch)
            else:
                board[rank * 8 + file_] = PIECE_LOOKUP[ch]
                file_ += 1
        rank -= 1
    rights = 0
    if castling != "-":
        for ch in castling:
            rights |= CASTLING[ch]
    ep_square = None
    if ep != "-":
        ep_square = (ord(ep[0]) - ord("a")) + (int(ep[1]) - 1) * 8
    return board, side, rights, ep_square


def on_board(file_, rank):
    return 0 <= file_ < 8 and 0 <= rank < 8


def enemy_of(piece):
    return BLACK if piece & WHITE else WHITE


def pawn_moves(board, square, piece, ep_square):
    moves = []
    file_, rank = square % 8, square // 8
    direction = 1 if piece & WHITE else -1
    start_rank = 1 if piece & WHITE else 6
    last_rank = 7 if piece & WHITE else 0
    promotions = (QUEEN, ROOK, BISHOP, KNIGHT)

    one = square + direction * 8
    if on_board(file_, rank + direction) and board[one] is None:
        if rank + direction == last_rank:
            for promo in promotions:
                moves.append((one, promo))
        else:
            moves.append((one, None))
        two = square + 2 * direction * 8
        if rank == start_rank and board[two] is None:
            moves.append((two, None))
    for df in (-1, 1):
        if not on_board(file_ + df, rank + direction):
            continue
        target = square + direction * 8 + df
        tfile, trank = target % 8, target // 8
        if on_board(tfile, trank) and (board[target] is not None or target == ep_square) and \
                (board[target] is None or board[target] & enemy_of(piece)):
            if trank == last_rank:
                for promo in promotions:
                    moves.append((target, promo))
            else:
                moves.append((target, None))
    return moves


def slider_moves(board, square, piece, offsets):
    moves = []
    for df, dr in offsets:
        file_, rank = square % 8, square // 8
        file_ += df
        rank += dr
        while on_board(file_, rank):
            target = rank * 8 + file_
            if board[target] is None:
                moves.append(target)
            else:
                if board[target] & enemy_of(piece):
                    moves.append(target)
                break
            file_ += df
            rank += dr
    return moves


def leaper_moves(board, square, piece, offsets):
    moves = []
    file_, rank = square % 8, square // 8
    for df, dr in offsets:
        tfile, trank = file_ + df, rank + dr
        if not on_board(tfile, trank):
            continue
        target = trank * 8 + tfile
        if board[target] is None or board[target] & enemy_of(piece):
            moves.append(target)
    return moves


def castling_moves(board, side, rights):
    if side == "w":
        king, home = KING | WHITE, 4
        rooks = {1: 7, 2: 0}
        king_dest = {1: 6, 2: 2}
        between = {1: (5, 6), 2: (1, 2, 3)}
        attack_squares = {1: (4, 5, 6), 2: (2, 3, 4)}
        enemy = BLACK
    else:
        king, home = KING | BLACK, 60
        rooks = {4: 63, 8: 56}
        king_dest = {4: 62, 8: 58}
        between = {4: (61, 62), 8: (57, 58, 59)}
        attack_squares = {4: (60, 61, 62), 8: (58, 59, 60)}
        enemy = WHITE

    moves = []
    if board[home] != king:
        return moves
    for right, rook in rooks.items():
        if not (rights & right):
            continue
        if board[rook] != (ROOK | (WHITE if side == "w" else BLACK)):
            continue
        if any(board[s] is not None for s in between[right]):
            continue
        if any(square_attacked(board, s, enemy) for s in attack_squares[right]):
            continue
        moves.append((king_dest[right], None))
    return moves



def make_move(board, origin, piece, target, promo, side, ep_square):
    """Apply a move; returns a token describing what changed so the
    caller can undo it."""
    target_original = board[target]
    capture_square = None
    capture_original = None
    rook_from = None
    rook_to = None
    rook_piece = None

    if piece & 7 == PAWN and target == ep_square:
        capture_square = target + (-8 if side == "w" else 8)  # removed pawn sits one rank behind
        capture_original = board[capture_square]
        board[capture_square] = None
    placed = piece if promo is None else promo | (piece & (WHITE | BLACK))
    if piece & 7 == KING and target in (2, 6, 58, 62) and abs(target - origin) == 2:
        rook_from = 0 if target == 2 else 7 if target == 6 else 56 if target == 58 else 63
        rook_to = 3 if target == 2 else 5 if target == 6 else 59 if target == 58 else 61
        rook_piece = board[rook_from]
        board[rook_from] = None
        board[rook_to] = rook_piece
    board[target] = placed
    board[origin] = None
    return target_original, capture_square, capture_original, rook_from, rook_to, rook_piece


def unmake_move(board, origin, piece, target, promo, side, state, ep_square):
    target_original, capture_square, capture_original, rook_from, rook_to, rook_piece = state
    board[origin] = piece
    board[target] = target_original
    if capture_square is not None:
        board[capture_square] = capture_original
    if rook_from is not None:
        board[rook_to] = None
        board[rook_from] = rook_piece


def next_rights(rights, origin, piece, side):
    new_rights = rights
    if piece & 7 == KING:
        if side == "w":
            new_rights &= ~(1 | 2)
        else:
            new_rights &= ~(4 | 8)
    elif piece & 7 == ROOK:
        if origin == 0:
            new_rights &= ~2
        elif origin == 7:
            new_rights &= ~1
        elif origin == 56:
            new_rights &= ~8
        elif origin == 63:
            new_rights &= ~4
    return new_rights


def ep_square_of(board, side):
    # En passant target: derived from the board's last double push, which
    # this simple engine tracks by checking both middle ranks for a
    # reachable double push position is not possible; instead the caller
    # passes ep explicitly. This function is only used by the make/unmake
    # undo path, which records the capture square explicitly.
    return None

def generate(board, side, rights, ep_square):
    moves = []
    enemy = WHITE if side == "b" else BLACK
    for square, piece in enumerate(board):
        if piece is None or not (piece & (WHITE if side == "w" else BLACK)):
            continue
        ptype = piece & 7
        if ptype == PAWN:
            for target, promo in pawn_moves(board, square, piece, ep_square):
                moves.append((square, piece, target, promo))
        elif ptype == KNIGHT:
            for target in leaper_moves(board, square, piece, KNIGHT_OFFSETS):
                moves.append((square, piece, target, None))
        elif ptype == KING:
            for target in leaper_moves(board, square, piece, KING_OFFSETS):
                moves.append((square, piece, target, None))
        elif ptype == ROOK:
            for target in slider_moves(board, square, piece, ROOK_OFFSETS):
                moves.append((square, piece, target, None))
        elif ptype == BISHOP:
            for target in slider_moves(board, square, piece, BISHOP_OFFSETS):
                moves.append((square, piece, target, None))
        elif ptype == QUEEN:
            for target in slider_moves(board, square, piece, ROOK_OFFSETS + BISHOP_OFFSETS):
                moves.append((square, piece, target, None))

    for target, promo in castling_moves(board, side, rights):
        moves.append((home_square(board, side), KING | (WHITE if side == "w" else BLACK),
                      target, promo))

    legal = []
    for origin, piece, target, promo in moves:
        if board[target] is not None and board[target] & 7 == KING:
            continue  # the enemy king is never capturable
        state = make_move(board, origin, piece, target, promo, side, ep_square)
        king_square = target if piece & 7 == KING else find_king(board, side)
        if not square_attacked(board, king_square, enemy):
            legal.append((origin, piece, target, promo))
        unmake_move(board, origin, piece, target, promo, side, state, ep_square)
    return legal


def home_square(board, side):
    return 4 if side == "w" else 60


def find_king(board, side):
    for square, piece in enumerate(board):
        if piece == (KING | (WHITE if side == "w" else BLACK)):
            return square
    return -1


def square_attacked(board, square, by_color):
    sfile, srank = square % 8, square // 8
    for origin, piece in enumerate(board):
        if piece is None or not (piece & by_color):
            continue
        ptype = piece & 7
        ofile, orank = origin % 8, origin // 8
        df, dr = ofile - sfile, orank - srank
        if ptype == PAWN:
            direction = 1 if piece & WHITE else -1
            if abs(df) == 1 and dr == -direction:
                return True
        elif ptype == KNIGHT:
            if (abs(df), abs(dr)) in ((1, 2), (2, 1)):
                return True
        elif ptype == KING:
            if max(abs(df), abs(dr)) == 1:
                return True
        else:
            if df == 0 or dr == 0:
                if ptype in (ROOK, QUEEN):
                    step = (0, 1) if dr > 0 else (0, -1) if dr < 0 else \
                           (1, 0) if df > 0 else (-1, 0)
                    if ray_clear(board, square, origin, step):
                        return True
            elif abs(df) == abs(dr):
                if ptype in (BISHOP, QUEEN):
                    step = (1 if df > 0 else -1, 1 if dr > 0 else -1)
                    if ray_clear(board, square, origin, step):
                        return True
    return False


def ray_clear(board, square, origin, step):
    file_, rank = square % 8, square // 8
    file_ += step[0]
    rank += step[1]
    while (file_, rank) != (origin % 8, origin // 8):
        if board[rank * 8 + file_] is not None:
            return False
        file_ += step[0]
        rank += step[1]
    return True


def perft(board, side, rights, ep_square, depth):
    if depth == 0:
        return 1
    moves = generate(board, side, rights, ep_square)
    if depth == 1:
        return len(moves)
    count = 0
    next_side = "b" if side == "w" else "w"
    for origin, piece, target, promo in moves:
        new_ep = None
        if piece & 7 == PAWN and abs(target - origin) == 16:
            new_ep = (origin + target) // 2
        state = make_move(board, origin, piece, target, promo, side, ep_square)
        count += perft(board, next_side, next_rights(rights, origin, piece, side),
                       new_ep, depth - 1)
        unmake_move(board, origin, piece, target, promo, side, state, ep_square)
    return count


START_FEN = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"


def main():
    if len(sys.argv) not in (2, 3):
        print(__doc__.strip(), file=sys.stderr)
        return 2
    if len(sys.argv) == 3:
        fen, depth_text = sys.argv[1], sys.argv[2]
    else:
        fen, depth_text = START_FEN, sys.argv[1]
    try:
        depth = int(depth_text)
    except ValueError:
        print("depth must be an integer", file=sys.stderr)
        return 2
    if not 0 <= depth <= 6:
        print("depth out of range (0..6)", file=sys.stderr)
        return 2
    try:
        board, side, rights, ep_square = parse_fen(fen)
    except (ValueError, KeyError, IndexError):
        print("invalid FEN", file=sys.stderr)
        return 2
    print(perft(board, side, rights, ep_square, depth))
    return 0


if __name__ == "__main__":
    sys.exit(main())
