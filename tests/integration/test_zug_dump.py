#!/usr/bin/env python3
"""Process-level integration tests for zug-dump.

Exercises the built zug-dump binary as a subprocess: argument
handling, exit codes, stdout/stderr separation, and the output
contract. Python 3 standard library only. The path to the built
binary arrives as sys.argv[1] (CTest passes $<TARGET_FILE:zug-dump>).

The script is self-contained and deterministic: it writes no files,
uses no network, and does not depend on the working directory. Any
failed check prints a diagnostic on stderr and exits non-zero.
"""

import os
import sys

sys.path.insert(0, os.path.dirname(__file__))

from integration_lib import check, fail, run

START_FEN = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"


def main():
    if len(sys.argv) != 2:
        fail(f"usage: {sys.argv[0]} <path-to-zug-dump>")
    binary = sys.argv[1]

    # 1. --help: exit 0, usage on stdout, stderr empty.
    result = run(binary, ["--help"])
    check(result.returncode == 0, "--help exits 0", result)
    check("Usage" in result.stdout, "--help prints Usage on stdout", result)
    check(result.stderr == "", "--help leaves stderr empty", result)

    # 2. --version: exit 0, stdout starts with "zug-dump ".
    result = run(binary, ["--version"])
    check(result.returncode == 0, "--version exits 0", result)
    check(
        result.stdout.startswith("zug-dump "),
        "--version prints 'zug-dump <version>'",
        result,
    )

    # 3. No position: exit 2, stdout empty, stderr non-empty.
    result = run(binary, [])
    check(result.returncode == 2, "no position exits 2", result)
    check(result.stdout == "", "no position leaves stdout empty", result)
    check(result.stderr != "", "no position writes to stderr", result)

    # 4. Conflicting position sources: exit 2.
    result = run(binary, ["--startpos", "--fen", START_FEN])
    check(result.returncode == 2, "conflicting sources exit 2", result)
    check(result.stdout == "", "conflicting sources leave stdout empty", result)

    # 5. Invalid FEN: exit 3, stderr names the error, stdout empty.
    result = run(binary, ["--fen", "not a fen"])
    check(result.returncode == 3, "invalid FEN exits 3", result)
    check("invalid FEN" in result.stderr, "invalid FEN diagnostic", result)
    check(result.stdout == "", "invalid FEN leaves stdout empty", result)

    # 6. Unknown option: exit 2, stderr names it.
    result = run(binary, ["--startpos", "--bogus"])
    check(result.returncode == 2, "unknown option exits 2", result)
    check("--bogus" in result.stderr, "unknown option named on stderr", result)

    # 7. --startpos --hash: exit 0, the pinned startpos Zobrist hash.
    result = run(binary, ["--startpos", "--hash"])
    check(result.returncode == 0, "--hash exits 0", result)
    check(
        "Hash: 0x33c0c7a783c11083" in result.stdout,
        "--hash prints the startpos hash",
        result,
    )

    # 8. --startpos --legal-moves: exit 0, 20 legal moves.
    result = run(binary, ["--startpos", "--legal-moves"])
    check(result.returncode == 0, "--legal-moves exits 0", result)
    check(
        "Legal moves: 20" in result.stdout,
        "--legal-moves counts 20 moves",
        result,
    )

    # 9. --startpos --move e7e5: a well-formed move that is illegal in
    #    the startpos (white is to move): exit 4.
    result = run(binary, ["--startpos", "--move", "e7e5"])
    check(result.returncode == 4, "illegal move exits 4", result)
    check("illegal move" in result.stderr, "illegal move diagnostic", result)

    # 10. --startpos --print-fen: exit 0, stdout contains the
    #     canonical startpos FEN.
    result = run(binary, ["--startpos", "--print-fen"])
    check(result.returncode == 0, "--print-fen exits 0", result)
    check(
        START_FEN in result.stdout,
        "--print-fen prints the canonical startpos FEN",
        result,
    )

    # 11. Stream separation: a successful run writes nothing to stderr;
    #     a failing run writes nothing to stdout.
    result = run(binary, ["--startpos", "--hash"])
    check(result.stderr == "", "--hash leaves stderr empty", result)
    result = run(binary, ["--fen", "not a fen"])
    check(result.stdout == "", "invalid FEN leaves stdout empty", result)

    print("integration_zug_dump: all checks passed")


if __name__ == "__main__":
    main()
