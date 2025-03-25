#!/usr/bin/env bash
# Format (or check) all first-party Zug C sources with clang-format.
# Vendored third-party code and build output are excluded.
#
# Usage:
#   ./tools/run-clang-format.sh           # format in place
#   ./tools/run-clang-format.sh --check   # check only, never modifies files

set -euo pipefail

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"

check_only=0
case "${1:-}" in
    --check)
        check_only=1
        ;;
    "")
        ;;
    *)
        echo "usage: $0 [--check]" >&2
        exit 2
        ;;
esac

if ! command -v clang-format >/dev/null 2>&1; then
    echo "error: clang-format not found (install: sudo apt install clang-format)" >&2
    exit 1
fi

mapfile -t sources < <(find "$repo_root/apps" "$repo_root/include" \
    "$repo_root/src" "$repo_root/tests" \
    \( -name '*.c' -o -name '*.h' \) -type f | sort)

status=0
for file in "${sources[@]}"; do
    if [ "$check_only" -eq 1 ]; then
        if ! clang-format --dry-run --Werror "$file" >/dev/null; then
            echo "format check failed: ${file#"$repo_root"/}" >&2
            status=1
        fi
    else
        clang-format -i "$file"
    fi
done

if [ "$check_only" -eq 1 ] && [ "$status" -ne 0 ]; then
    echo "run './tools/run-clang-format.sh' to fix formatting" >&2
    exit 1
fi
