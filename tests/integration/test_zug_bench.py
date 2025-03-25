#!/usr/bin/env python3
"""Process-level integration tests for zug-bench."""

import os
import sys

sys.path.insert(0, os.path.dirname(__file__))

from integration_lib import check, fail, run

PREFIX = "integration_zug_bench"


def main():
    if len(sys.argv) != 2:
        fail(PREFIX, f"usage: {sys.argv[0]} <path-to-zug-bench>")
    binary = sys.argv[1]

    result = run(PREFIX, binary)
    lines = result.stdout.splitlines()
    check(PREFIX, result.returncode == 0, "benchmark exits 0", result)
    check(PREFIX, result.stderr == "", "benchmark stderr is empty", result)
    check(
        PREFIX,
        len([line for line in lines if line.startswith("bench ") and
             not line.startswith("bench total")]) == 6,
        "benchmark prints six case lines",
        result,
    )
    check(PREFIX, lines[-1] == "bench total nodes 2906",
          "benchmark total is 2906", result)

    result = run(PREFIX, binary, ["--help"])
    check(PREFIX, result.returncode == 0, "--help exits 0", result)
    check(PREFIX, "Usage" in result.stdout, "--help prints Usage", result)
    check(PREFIX, result.stderr == "", "--help stderr is empty", result)

    result = run(PREFIX, binary, ["--version"])
    check(PREFIX, result.returncode == 0, "--version exits 0", result)
    check(PREFIX, result.stdout.startswith("zug-bench "),
          "--version prints benchmark version", result)

    result = run(PREFIX, binary, ["--bogus"])
    check(PREFIX, result.returncode == 2, "unknown option exits 2", result)
    check(PREFIX, "--bogus" in result.stderr, "unknown option named", result)
    check(PREFIX, result.stdout == "", "unknown option leaves stdout empty", result)

    print(f"{PREFIX}: all checks passed")


if __name__ == "__main__":
    main()
