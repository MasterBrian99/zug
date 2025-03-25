#!/usr/bin/env python3
"""Process-level integration tests for the asynchronous Zug UCI engine."""

import os
import re
import sys

sys.path.insert(0, os.path.dirname(__file__))

from integration_lib import LiveProcess, check, fail, run

PREFIX = "integration_zug"
MOVE_RE = re.compile(r"bestmove [a-h][1-8][a-h][1-8][nbrq]?$")
PV_MOVE_RE = re.compile(r"^[a-h][1-8][a-h][1-8][nbrq]?$|^$")


def uci(binary, text):
    return run(PREFIX, binary, input_text=text)


def check_info_lines(result, label):
    info_lines = [
        line for line in result.stdout.splitlines() if line.startswith("info depth ")
    ]
    check(PREFIX, bool(info_lines), f"{label} emits info", result)
    for line in info_lines:
        tokens = line.split()
        check(PREFIX, len(tokens) >= 9, f"{label} info has fields", result)
        check(PREFIX, tokens[0:2] == ["info", "depth"],
              f"{label} info prefix", result)
        check(PREFIX, tokens[3] == "score", f"{label} info score field", result)
        check(PREFIX, tokens[4] in ("cp", "mate"),
              f"{label} info score type", result)
        check(PREFIX, tokens[6] == "nodes", f"{label} info nodes field", result)
        check(PREFIX, tokens[8] == "pv", f"{label} info pv field", result)
        check(PREFIX, all(PV_MOVE_RE.fullmatch(move) for move in tokens[9:]),
              f"{label} info PV moves are well formed", result)
    return info_lines


def assert_info_head_matches_bestmove(result, info_lines, label):
    bestmove = result.stdout.split("bestmove ", 1)[1].splitlines()[0]
    last_pv = info_lines[-1].split()[9:]
    if last_pv:
        check(PREFIX, last_pv[0] == bestmove,
              f"{label} PV starts with bestmove", result)


def live(binary):
    process = LiveProcess(binary)
    process.send("uci")
    process.read_until(lambda line, _: line == "uciok")
    return process


def main():
    if len(sys.argv) != 2:
        fail(PREFIX, f"usage: {sys.argv[0]} <path-to-zug>")
    binary = sys.argv[1]

    result = run(PREFIX, binary, ["--help"])
    check(PREFIX, result.returncode == 0, "--help exits 0", result)
    check(PREFIX, "Usage" in result.stdout, "--help prints Usage", result)
    check(PREFIX, result.stderr == "", "--help leaves stderr empty", result)

    result = run(PREFIX, binary, ["--version"])
    check(PREFIX, result.returncode == 0, "--version exits 0", result)
    check(PREFIX, result.stdout.startswith("zug "), "--version prints version", result)

    result = run(PREFIX, binary, ["--bogus"])
    check(PREFIX, result.returncode == 2, "unknown option exits 2", result)
    check(PREFIX, "--bogus" in result.stderr, "unknown option named", result)

    result = uci(binary, "uci\nisready\nquit\n")
    check(PREFIX, result.returncode == 0, "handshake exits 0", result)
    check(PREFIX, "id name zug" in result.stdout, "uci prints id", result)
    check(PREFIX, "uciok" in result.stdout, "uci prints uciok", result)
    check(PREFIX, "readyok" in result.stdout, "isready prints readyok", result)

    result = uci(binary, "position startpos\ngo depth 2\n")
    check(PREFIX, result.returncode == 0, "depth session exits 0", result)
    check(PREFIX, "bestmove e2e4" in result.stdout, "depth 2 pin", result)
    depth_info = check_info_lines(result, "depth 2")
    assert_info_head_matches_bestmove(result, depth_info, "depth 2")

    result = uci(binary, "position fen 6k1/5ppp/8/8/8/8/8/R3K3 w - - 0 1\ngo depth 1\n")
    check(PREFIX, "score mate 1" in result.stdout, "mate score pin", result)
    check(PREFIX, "bestmove a1a8" in result.stdout, "mate move pin", result)
    check_info_lines(result, "mate depth")

    result = uci(binary, "position startpos moves e2e4 e7e5\ngo depth 1\n")
    check(PREFIX, result.returncode == 0, "move sequence exits 0", result)
    check(PREFIX, MOVE_RE.search(result.stdout.splitlines()[-1]) is not None,
          "move sequence produces a legal-shaped bestmove", result)

    result = uci(binary, "position startpos\ngo movetime 100\n")
    check(PREFIX, result.returncode == 0, "movetime exits 0", result)
    check(PREFIX, result.stdout.count("bestmove ") == 1,
          "movetime emits one bestmove", result)
    movetime_info = check_info_lines(result, "movetime")
    assert_info_head_matches_bestmove(result, movetime_info, "movetime")

    clock_input = ("position startpos\n"
                   "go wtime 60000 btime 60000 winc 100 binc 100 "
                   "movestogo 40\n")
    result = uci(binary, clock_input)
    check(PREFIX, result.returncode == 0, "clock control exits 0", result)
    check(PREFIX, result.stdout.count("bestmove ") == 1,
          "clock control emits one bestmove", result)
    check_info_lines(result, "clock control")

    result = uci(binary, "go wtime 100 btime 200 wtime 300\n")
    check(PREFIX, result.returncode == 0, "duplicate clock field is nonfatal", result)
    check(PREFIX, "info string error" in result.stdout,
          "duplicate clock field reports error", result)

    result = uci(binary, "go wtime 100\n")
    check(PREFIX, result.returncode == 0, "incomplete clock is nonfatal", result)
    check(PREFIX, "unsupported go mode" in result.stdout,
          "incomplete clock is unsupported", result)

    process = live(binary)
    process.send("position startpos")
    process.send("go infinite")
    process.read_until(lambda line, _: line.startswith("info depth 2"))
    process.send("stop")
    lines = process.read_until(lambda line, _: line.startswith("bestmove "))
    check(PREFIX, sum(line.startswith("bestmove ") for line in lines) == 1,
          "stop emits one bestmove")
    check(PREFIX, process.close()[0] == 0, "stop process exits 0")

    process = live(binary)
    process.send("position startpos")
    process.send("go ponder")
    process.read_until(lambda line, _: line.startswith("info depth 2"))
    process.send("ponderhit")
    process.send("stop")
    lines = process.read_until(lambda line, _: line.startswith("bestmove "))
    check(PREFIX, sum(line.startswith("bestmove ") for line in lines) == 1,
          "ponderhit search emits one bestmove")
    check(PREFIX, process.close()[0] == 0, "ponder process exits 0")

    process = live(binary)
    process.send("position startpos")
    process.send("go searchmoves e2e4")
    process.read_until(lambda line, _: line.startswith("info depth 1"))
    process.send("stop")
    lines = process.read_until(lambda line, _: line.startswith("bestmove "))
    bestmove = next(line.split()[1] for line in lines if line.startswith("bestmove "))
    check(PREFIX, bestmove == "e2e4", "searchmoves restricts bestmove")
    process.close()

    process = live(binary)
    process.send("position startpos")
    process.send("go infinite")
    process.read_until(lambda line, _: line.startswith("info depth 1"))
    process.send("go depth 1")
    lines = process.read_until(lambda line, _: line.startswith("info string error"))
    check(PREFIX, any("search already running" in line for line in lines),
          "busy second go is rejected")
    process.send("quit")
    process.close()

    result = uci(binary, "position fen 7k/5K2/6Q1/8/8/8/8/8 b - - 0 1\ngo infinite\n")
    check(PREFIX, result.stdout.rstrip().endswith("bestmove 0000"),
          "terminal infinite search returns 0000", result)

    result = uci(binary, "position fen not-a-fen\n")
    check(PREFIX, result.returncode == 0, "bad FEN is nonfatal", result)
    check(PREFIX, "info string error" in result.stdout, "bad FEN reports error", result)

    result = uci(binary, "position startpos moves e2e5\n")
    check(PREFIX, result.returncode == 0, "illegal move is nonfatal", result)
    check(PREFIX, "info string error" in result.stdout, "illegal move reports error", result)

    result = uci(binary, "frobnicate\n")
    check(PREFIX, result.returncode == 0, "unknown command is nonfatal", result)
    check(PREFIX, result.stdout == "", "unknown command is ignored", result)

    print(f"{PREFIX}: all checks passed")


if __name__ == "__main__":
    main()
