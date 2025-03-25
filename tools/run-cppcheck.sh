#!/usr/bin/env bash
# Run cppcheck over all first-party Zug C sources using the include
# paths and defines recorded in the compile_commands.json exported by
# a CMake preset build.
#
# Usage:
#   ./tools/run-cppcheck.sh            # use build/debug-clang
#   ./tools/run-cppcheck.sh <preset>   # use build/<preset>
#
# Required: cppcheck must be installed (install: sudo apt install
# cppcheck). cppcheck's --project mode cannot be combined with a file
# selection on this cppcheck version, so the per-file -I/-D flags are
# read from the compile database and cppcheck is invoked per source
# file. The enabled check families follow a priority
# order (undefined behavior, memory safety, correctness,
# portability, maintainability, style): cppcheck's `warning` family
# covers the correctness/memory/UB detectors, and `performance` and
# `portability` cover the portability/maintainability detectors. The
# `style` family is intentionally NOT enabled, mirroring the
# run-clang-tidy.sh policy of keeping the signal on real defects
# rather than style heuristics.
#
# Only first-party sources (apps/, src/, tests/) are analyzed; the
# vendored Unity source in the compile database is skipped, so
# vendored code is never analyzed or modified.
# Unity's variadic RUN_TEST macro is not modeled correctly by
# cppcheck (syntax error at every call site); unity_internals.h
# guards it with #ifndef RUN_TEST, so a plain function-like
# definition is supplied for the test files.
#
# Findings are treated as failures (--error-exitcode=1).

set -euo pipefail

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
preset="${1:-debug-clang}"
build_dir="$repo_root/build/$preset"

if ! command -v cppcheck >/dev/null 2>&1; then
    echo "error: cppcheck not found (install: sudo apt install cppcheck)" >&2
    exit 1
fi
if [ ! -f "$build_dir/compile_commands.json" ]; then
    echo "error: $build_dir/compile_commands.json not found" >&2
    echo "configure the preset first, e.g. cmake --preset $preset" >&2
    exit 1
fi

status=0
while IFS=$'\t' read -r file flags; do
    read -r -a flag_array <<< "$flags"
    extra=()
    case "$file" in
        */tests/*)
            # Unity's variadic RUN_TEST macro is not modeled by
            # cppcheck; unity_internals.h guards its own definition
            # with #ifndef RUN_TEST, so supply a single-argument form
            # (every first-party test calls RUN_TEST with one arg).
            extra+=("-DRUN_TEST(func)=UnityDefaultTestRun(func,#func,__LINE__)")
            ;;
    esac
    if ! cppcheck "${flag_array[@]}" "${extra[@]}" \
        --enable=warning,performance,portability \
        --std=c17 \
        --error-exitcode=1 \
        --inline-suppr \
        "$file"; then
        echo "cppcheck failed: ${file#"$repo_root"/}" >&2
        status=1
    fi
done < <(python3 - "$build_dir/compile_commands.json" <<'PYEOF'
import json
import os
import sys

with open(sys.argv[1], encoding="utf-8") as handle:
    database = json.load(handle)

for entry in database:
    path = entry["file"]
    if "/third_party/" in path:
        continue
    if not any(part in path for part in ("/apps/", "/src/", "/tests/")):
        continue
    args = entry.get("arguments")
    if args is None:
        args = entry.get("command", "").split()
    flags = []
    for arg in args:
        if arg.startswith("-D"):
            flags.append(arg)
        elif arg.startswith("-I"):
            include = arg[2:]
            if not os.path.isabs(include):
                include = os.path.normpath(
                    os.path.join(entry["directory"], include))
            flags.append("-I" + include)
    print(path + "\t" + " ".join(flags))
PYEOF
)

if [ "$status" -ne 0 ]; then
    echo "cppcheck reported findings (see above)" >&2
    exit 1
fi
echo "cppcheck: no findings"
