#!/usr/bin/env bash
# Run clang-tidy over all first-party Zug C sources using the
# compile_commands.json exported by a CMake preset build.
#
# Usage:
#   ./tools/run-clang-tidy.sh            # use build/debug-clang
#   ./tools/run-clang-tidy.sh <preset>   # use build/<preset>
#
# Required: clang-tidy must be installed (install: sudo apt install
# clang-tidy). The check set follows a priority
# order (undefined behavior, memory safety, correctness, portability,
# maintainability, style): the analyzer plus the bug/performance/
# portability/misc families. Style checks (readability-*) are
# intentionally excluded to keep the signal on real defects.
#
# Two families are excluded with justification:
#   - misc-include-cleaner: recommends directly including the exact
#     transitive header for every symbol. Zug's module headers are
#     self-contained by design (include/zug/*.h include their own
#     dependencies), so the project convention is to include the
#     module header, not its internals; adopting this check would
#     churn every file without a defect being present.
#   - clang-analyzer-security.insecureAPI.DeprecatedOrUnsafeBuffer-
#     Handling: recommends C11 Annex K "_s" functions (fprintf_s,
#     memcpy_s, ...). Annex K is optional in C11, effectively
#     Microsoft-only, and outside the project's target runtime;
#     Zug already uses the bounded standard
#     functions (snprintf, length-checked memcpy). Adopting Annex K
#     would be a portability regression.
#   - bugprone-easily-swappable-parameters: fires on every adjacent
#     pair of convertible parameters, including clearly named and
#     test-protected internal helpers throughout the codebase (the
#     first full run flagged 8/8 pre-existing signatures with no
#     defect). It is a style heuristic, not a defect detector for
#     this codebase; the agreement tests protect the call sites.
#
# Warnings are treated as failures (--warnings-as-errors).
# --header-filter restricts diagnostics to first-party code, so
# vendored third-party headers (Unity) cannot produce findings.
# Headers are not checked as translation units; they are checked
# through the translation units that include them.

set -euo pipefail

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
preset="${1:-debug-clang}"
build_dir="$repo_root/build/$preset"
checks="clang-analyzer-*,bugprone-*,performance-*,portability-*,misc-*,\
-misc-include-cleaner,\
-clang-analyzer-security.insecureAPI.DeprecatedOrUnsafeBufferHandling,\
-bugprone-easily-swappable-parameters"
header_filter="$repo_root/(apps|src|include|tests)/"

if ! command -v clang-tidy >/dev/null 2>&1; then
    echo "error: clang-tidy not found (install: sudo apt install clang-tidy)" >&2
    exit 1
fi
if [ ! -f "$build_dir/compile_commands.json" ]; then
    echo "error: $build_dir/compile_commands.json not found" >&2
    echo "configure the preset first, e.g. cmake --preset $preset" >&2
    exit 1
fi

mapfile -t sources < <(find "$repo_root/apps" "$repo_root/src" \
    "$repo_root/tests" -name '*.c' -type f | sort)

status=0
for file in "${sources[@]}"; do
    if ! clang-tidy -p "$build_dir" --checks="$checks" \
        --warnings-as-errors='*' --header-filter="$header_filter" \
        "${file#"$repo_root"/}"; then
        echo "clang-tidy failed: ${file#"$repo_root"/}" >&2
        status=1
    fi
done

if [ "$status" -ne 0 ]; then
    echo "clang-tidy reported findings (see above)" >&2
    exit 1
fi
echo "clang-tidy: no findings"
