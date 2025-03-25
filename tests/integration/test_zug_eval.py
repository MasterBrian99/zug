#!/usr/bin/env python3
"""Process-level integration tests for zug-eval.

Exercises the built zug-eval binary as a subprocess: argument
handling, exit codes, stdout/stderr separation, and the output
contract. Python 3 standard library only. The path to the built
binary arrives as sys.argv[1] (CTest passes $<TARGET_FILE:zug-eval>).

The script is self-contained and deterministic: it writes no files,
uses no network, and does not depend on the working directory. Any
failed check prints a diagnostic on stderr and exits non-zero.
"""

import os
import sys

sys.path.insert(0, os.path.dirname(__file__))

from integration_lib import check, fail, run

ROOK_FEN = "4k3/8/8/8/8/8/8/R3K3 w - - 0 1"
ROOK_FEN_BLACK = "4k3/8/8/8/8/8/8/R3K3 b - - 0 1"

TERM_LINES = (
    "material:",
    "piece_square:",
    "doubled_pawns:",
    "isolated_pawns:",
    "passed_pawns:",
    "bishop_pair:",
    "tempo:",
    "mobility:",
    "king_safety:",
    "pawn_shield:",
    "endgame_phase:",
    "passed_advancement:",
    "rook_open_file:",
)


def parse_term_line(line, result):
    """Parse '<name>: white=<n> black=<n>' into (name, white, black)."""
    try:
        name, rest = line.split(": ", 1)
        white_text, black_text = rest.split(" ")
        assert white_text.startswith("white=")
        assert black_text.startswith("black=")
        return name, int(white_text[6:]), int(black_text[6:])
    except (ValueError, AssertionError):
        fail(f"malformed term line: {line!r}", result)


def parse_evaluation(stdout):
    for line in stdout.splitlines():
        if line.startswith("evaluation: "):
            try:
                return int(line[len("evaluation: ") :])
            except ValueError:
                fail(f"evaluation line is not an integer: {line!r}")
    fail(f"no 'evaluation:' line in stdout: {stdout!r}")


def main():
    if len(sys.argv) != 2:
        fail(f"usage: {sys.argv[0]} <path-to-zug-eval>")
    binary = sys.argv[1]

    # 1. --help: exit 0, usage on stdout, stderr empty.
    result = run(binary, ["--help"])
    check(result.returncode == 0, "--help exits 0", result)
    check("Usage" in result.stdout, "--help prints Usage on stdout", result)
    check("--fen" in result.stdout, "--help documents --fen", result)
    check(result.stderr == "", "--help leaves stderr empty", result)

    # 2. --version: exit 0, stdout starts with "zug-eval ".
    result = run(binary, ["--version"])
    check(result.returncode == 0, "--version exits 0", result)
    check(
        result.stdout.startswith("zug-eval "),
        "--version prints 'zug-eval <version>'",
        result,
    )

    # 3. No arguments: exit 2, stdout empty, stderr non-empty.
    result = run(binary, [])
    check(result.returncode == 2, "no arguments exits 2", result)
    check(result.stdout == "", "no arguments leaves stdout empty", result)
    check(result.stderr != "", "no arguments writes to stderr", result)

    # 4. Conflicting position sources: exit 2.
    result = run(binary, ["--startpos", "--fen", ROOK_FEN])
    check(result.returncode == 2, "conflicting sources exit 2", result)
    check(result.stdout == "", "conflicting sources leave stdout empty", result)

    # 5. Invalid FEN: exit 3, stderr names the error.
    result = run(binary, ["--fen", "not a fen"])
    check(result.returncode == 3, "invalid FEN exits 3", result)
    check("invalid FEN" in result.stderr, "invalid FEN diagnostic", result)
    check(result.stdout == "", "invalid FEN leaves stdout empty", result)

    # 6. Unknown option: exit 2, stderr mentions it.
    result = run(binary, ["--bogus"])
    check(result.returncode == 2, "unknown option exits 2", result)
    check("--bogus" in result.stderr, "unknown option named on stderr", result)

    # 7. Startpos: exit 0, the full breakdown, stderr empty. The
    #    starting position is perfectly symmetric, so every term line
    #    has white == black and the evaluation is 0 (the term values
    #    themselves are not all zero: material is the sum of piece
    #    values, 4000 per side). doubled/isolated/passed really are 0.
    result = run(binary, ["--startpos"])
    check(result.returncode == 0, "--startpos exits 0", result)
    check(result.stderr == "", "--startpos leaves stderr empty", result)
    lines = result.stdout.splitlines()
    check(
        len(lines) == 15, "--startpos prints exactly fifteen lines", result
    )
    for term in TERM_LINES:
        check(
            any(line.startswith(term) for line in lines),
            f"--startpos prints the {term} line",
            result,
        )
    for line in lines[:6] + lines[7:13]:
        name, white, black = parse_term_line(line, result)
        check(
            white == black,
            f"startpos term {name} is symmetric ({line!r})",
            result,
        )
    check(lines[6] == "tempo: white=10 black=0",
          "startpos tempo is side-to-move specific", result)
    for term in ("doubled_pawns:", "isolated_pawns:", "passed_pawns:",
                 "king_safety:", "endgame_phase:", "passed_advancement:",
                 "rook_open_file:"):
        check(
            f"{term} white=0 black=0" in result.stdout,
            f"--startpos prints the zero {term} line",
            result,
        )
    check("tempo: white=10 black=0" in result.stdout,
          "--startpos prints tempo", result)
    total_line = lines[13]
    check(total_line.startswith("total:"), "total line", result)
    _, total_white, total_black = parse_term_line(total_line, result)
    check(
        total_white - total_black == 10,
        "startpos totals include tempo", result
    )
    check(lines[14] == "evaluation: 10", "evaluation line is 10", result)

    # 8. White up a rook: exit 0, evaluation at least +400.
    result = run(binary, ["--fen", ROOK_FEN])
    check(result.returncode == 0, "rook FEN exits 0", result)
    score = parse_evaluation(result.stdout)
    check(score == 550, f"rook FEN evaluates 550 (got {score})", result)

    # 9. The only deliberate side-to-move dependence is tempo.
    result_white = run(binary, ["--fen", ROOK_FEN])
    result_black = run(binary, ["--fen", ROOK_FEN_BLACK])
    check(
        result_black.returncode == 0, "black-to-move rook FEN exits 0",
        result_black,
    )
    check(
        parse_evaluation(result_white.stdout) - parse_evaluation(result_black.stdout)
        == 20,
        "side to move changes only the tempo delta",
        result_black,
    )

    print("integration_zug_eval: all checks passed")


if __name__ == "__main__":
    main()
