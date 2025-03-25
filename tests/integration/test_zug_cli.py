#!/usr/bin/env python3
"""Integration tests for zug-cli scripted mode."""

import os
import sys

sys.path.insert(0, os.path.dirname(__file__))

from integration_lib import check, fail, run

START_FEN = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"
AFTER_E4 = "rnbqkbnr/pppppppp/8/8/4P3/8/PPPP1PPP/RNBQKBNR b KQkq e3 0 1"


def main():
    if len(sys.argv) != 2:
        fail(f"usage: {sys.argv[0]} <path-to-zug-cli>")
    binary = sys.argv[1]

    result = run(binary, ["--help"])
    check(result.returncode == 0, "help exits 0", result)
    check("play <MOVE>" in result.stdout, "help documents play", result)

    result = run(binary, ["--version"])
    check(result.returncode == 0, "version exits 0", result)
    check(result.stdout.startswith("zug-cli "), "version output", result)

    script = "position\nplay e2e4\nfenout\nhash\nundo\nfenout\nhash\nquit\n"
    result = run(binary, input_text=script)
    check(result.returncode == 0, "script exits 0", result)
    check("zug> " not in result.stdout, "script mode has no prompt", result)
    check(AFTER_E4 in result.stdout, "play outputs resulting FEN", result)
    check(START_FEN in result.stdout, "undo restores FEN", result)
    check("0x33c0c7a783c11083" in result.stdout, "hash output", result)
    check(result.stderr == "", "valid script leaves stderr empty", result)

    result = run(binary, input_text="play e2e5\nquit\n")
    check(result.returncode == 0, "illegal play is nonfatal", result)
    check("illegal move" in result.stderr, "illegal play diagnostic", result)

    result = run(binary, input_text="moves\ngo depth 1\ngo movetime 20\ngo wtime 1000 btime 1000 winc 10 binc 10 movestogo 20\nquit\n")
    check(result.returncode == 0, "search script exits 0", result)
    check(result.stdout.count("bestmove ") == 3, "all search modes return moves", result)
    check("e2e4" in result.stdout, "legal move list output", result)

    result = run(binary, input_text="fen bad bad bad bad bad bad\nquit\n")
    check(result.returncode == 0, "invalid FEN is nonfatal", result)
    check("invalid FEN" in result.stderr, "invalid FEN diagnostic", result)

    result = run(binary, input_text="help\n")
    check(result.returncode == 0, "EOF exits 0", result)
    check("Commands:" in result.stdout, "help command output", result)

    print("integration_zug_cli: all checks passed")


if __name__ == "__main__":
    main()
