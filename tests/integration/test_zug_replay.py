#!/usr/bin/env python3
"""Integration tests for zug-replay."""

import os
import sys

sys.path.insert(0, os.path.dirname(__file__))

from integration_lib import check, fail, run

START_FEN = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"
AFTER_E4 = "rnbqkbnr/pppppppp/8/8/4P3/8/PPPP1PPP/RNBQKBNR b KQkq e3 0 1"


def main():
    if len(sys.argv) != 2:
        fail(f"usage: {sys.argv[0]} <path-to-zug-replay>")
    binary = sys.argv[1]

    result = run(binary, ["--help"])
    check(result.returncode == 0, "help exits 0", result)
    check("--expect-fen" in result.stdout, "help documents expectations", result)

    result = run(binary, ["--version"])
    check(result.returncode == 0, "version exits 0", result)
    check(result.stdout.startswith("zug-replay "), "version output", result)

    result = run(binary, ["--startpos", "--move", "e2e4", "--final-only"])
    check(result.returncode == 0, "single move succeeds", result)
    check(f"final fen {AFTER_E4}" in result.stdout, "final FEN is canonical", result)
    check("final hash 0x" in result.stdout, "final hash is printed", result)

    result = run(binary, ["--startpos", "--move", "e2e4", "--move", "e7e5"])
    check(result.returncode == 0, "argument move sequence succeeds", result)
    check(result.stdout.count("ply ") == 2, "per-ply output is deterministic", result)

    result = run(
        binary,
        ["--fen", "r3k2r/8/8/8/8/8/8/R3K2R w KQkq - 0 1", "--move", "e1g1"],
    )
    check(result.returncode == 0, "castling replays", result)
    check("R4RK1" in result.stdout, "castling state is rendered", result)

    result = run(
        binary,
        ["--fen", "7k/P7/8/8/8/8/8/7K w - - 0 1", "--move", "a7a8q"],
    )
    check(result.returncode == 0, "promotion replays", result)
    check("Q6k" in result.stdout, "promotion state is rendered", result)

    result = run(
        binary,
        ["--fen", "4k3/8/8/3pP3/8/8/8/4K3 w - d6 0 2", "--move", "e5d6"],
    )
    check(result.returncode == 0, "en-passant replays", result)
    check("3P4" in result.stdout, "en-passant state is rendered", result)

    result = run(binary, ["--startpos", "--move", "e2e5"])
    check(result.returncode == 4, "illegal move exits 4", result)
    check(result.stdout == "", "illegal move leaves stdout empty", result)
    check("illegal move" in result.stderr, "illegal move is diagnosed", result)

    result = run(binary, ["--startpos", "--move", "e2"])
    check(result.returncode == 2, "malformed move exits 2", result)

    result = run(binary, ["--fen", "not a fen", "--move", "e2e4"])
    check(result.returncode == 3, "invalid FEN exits 3", result)

    result = run(binary, ["--startpos", "--move", "e2e4", "--expect-fen", AFTER_E4,
                          "--final-only"])
    check(result.returncode == 0, "expected FEN succeeds", result)

    result = run(binary, ["--startpos", "--move", "e2e4", "--expect-fen", START_FEN])
    check(result.returncode == 5, "FEN mismatch exits 5", result)

    result = run(binary, ["--startpos", "--stdin", "--final-only"],
                 input_text="e2e4\ne7e5\n# ignored\n")
    check(result.returncode == 0, "stdin replay succeeds", result)
    check(result.stdout.startswith("final fen "), "stdin final output", result)

    result = run(binary, ["--startpos", "--stdin", "--move", "e2e4"])
    check(result.returncode == 2, "conflicting move sources exit 2", result)

    print("integration_zug_replay: all checks passed")


if __name__ == "__main__":
    main()
