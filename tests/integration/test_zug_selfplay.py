#!/usr/bin/env python3
"""Integration tests for deterministic bounded selfplay."""

import os
import sys

sys.path.insert(0, os.path.dirname(__file__))

from integration_lib import check, fail, run


def main():
    if len(sys.argv) != 2:
        fail(f"usage: {sys.argv[0]} <path-to-zug-selfplay>")
    binary = sys.argv[1]

    result = run(binary, ["--help"])
    check(result.returncode == 0, "help exits 0", result)
    check("--plies" in result.stdout, "help documents plies", result)

    result = run(binary, ["--version"])
    check(result.returncode == 0, "version exits 0", result)
    check(result.stdout.startswith("zug-selfplay "), "version output", result)

    args = ["--startpos", "--plies", "4", "--depth", "1", "--verify"]
    first = run(binary, args)
    second = run(binary, args)
    check(first.returncode == 0, "short selfplay exits 0", first)
    check(first.stdout == second.stdout, "selfplay is byte deterministic", second)
    check("game 1 ply 1 move" in first.stdout, "selfplay emits moves", first)
    check("hash 0x" in first.stdout, "selfplay emits hashes", first)
    check("ply-limit" in first.stdout, "ply bound terminates game", first)
    check(first.stderr == "", "valid selfplay leaves stderr empty", first)

    result = run(binary, ["--fen", "4k3/8/8/8/8/8/8/4K3 w - - 0 1",
                          "--plies", "4", "--depth", "1", "--verify"])
    check(result.returncode == 0, "insufficient material exits 0", result)
    check("termination ply 0" in result.stdout, "termination is documented", result)

    result = run(binary, ["--startpos", "--plies", "4", "--depth", "1",
                          "--movetime", "5"])
    check(result.returncode == 2, "two search modes exit 2", result)

    result = run(binary, ["--startpos", "--depth", "1"])
    check(result.returncode == 2, "missing plies exits 2", result)

    result = run(binary, ["--startpos", "--plies", "4", "--depth", "1",
                          "--output", "/no/such/directory/out"])
    check(result.returncode == 1, "output failure exits 1", result)

    print("integration_zug_selfplay: all checks passed")


if __name__ == "__main__":
    main()
