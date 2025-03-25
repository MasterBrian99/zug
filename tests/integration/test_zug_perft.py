#!/usr/bin/env python3
"""Process-level integration tests for zug-perft.

Exercises the built zug-perft binary as a subprocess: argument
handling, exit codes, stdout/stderr separation, and the output
contract. Python 3 standard library only. The path to the built
binary arrives as sys.argv[1] (CTest passes $<TARGET_FILE:zug-perft>).

The script is self-contained and deterministic: it writes no files,
uses no network, and does not depend on the working directory. Any
failed check prints a diagnostic on stderr and exits non-zero.
"""

import os
import sys

sys.path.insert(0, os.path.dirname(__file__))

from integration_lib import check, fail, run


def main():
    if len(sys.argv) != 2:
        fail(f"usage: {sys.argv[0]} <path-to-zug-perft>")
    binary = sys.argv[1]

    # 1. --help: exit 0, usage on stdout, stderr empty.
    result = run(binary, ["--help"])
    check(result.returncode == 0, "--help exits 0", result)
    check("Usage" in result.stdout, "--help prints Usage on stdout", result)
    check(result.stderr == "", "--help leaves stderr empty", result)

    # 2. --version: exit 0, stdout starts with "zug-perft ".
    result = run(binary, ["--version"])
    check(result.returncode == 0, "--version exits 0", result)
    check(
        result.stdout.startswith("zug-perft "),
        "--version prints 'zug-perft <version>'",
        result,
    )

    # 3. No arguments: exit 2, stdout empty, stderr non-empty.
    result = run(binary, [])
    check(result.returncode == 2, "no arguments exits 2", result)
    check(result.stdout == "", "no arguments leaves stdout empty", result)
    check(result.stderr != "", "no arguments writes to stderr", result)

    # 4. Missing --depth: exit 2.
    result = run(binary, ["--startpos"])
    check(result.returncode == 2, "missing --depth exits 2", result)
    check(result.stdout == "", "missing --depth leaves stdout empty", result)

    # 5. --startpos --depth 4: exit 0, stdout exactly "197281\n".
    result = run(binary, ["--startpos", "--depth", "4"])
    check(result.returncode == 0, "startpos depth 4 exits 0", result)
    check(result.stdout == "197281\n", "startpos depth 4 = 197281", result)

    # 6. --startpos --depth 0: exit 0, stdout exactly "1\n".
    result = run(binary, ["--startpos", "--depth", "0"])
    check(result.returncode == 0, "startpos depth 0 exits 0", result)
    check(result.stdout == "1\n", "startpos depth 0 = 1", result)

    # 7. Invalid FEN: exit 3.
    result = run(binary, ["--fen", "not a fen", "--depth", "1"])
    check(result.returncode == 3, "invalid FEN exits 3", result)
    check("invalid FEN" in result.stderr, "invalid FEN diagnostic", result)

    # 8. Negative depth: exit 2.
    result = run(binary, ["--startpos", "--depth", "-1"])
    check(result.returncode == 2, "negative depth exits 2", result)

    # 9. --startpos --depth 2 --divide: exit 0, stdout ends with
    #    "Total 400".
    result = run(binary, ["--startpos", "--depth", "2", "--divide"])
    check(result.returncode == 0, "--divide exits 0", result)
    check(
        result.stdout.rstrip().endswith("Total 400"),
        "--divide totals 400",
        result,
    )

    print("integration_zug_perft: all checks passed")


if __name__ == "__main__":
    main()
