# Unity (vendored)

Unity is the C unit-test framework used by all Zug unit tests. It is
vendored into this repository so that builds have no network dependency.

* Upstream: <https://github.com/ThrowTheSwitch/Unity>
* Version: see `VERSION` (tag, commit, archive checksum, vendoring date)
* License: MIT, preserved unmodified in `LICENSE.txt`

Only the three core source files are vendored (`src/unity.c`,
`src/unity.h`, `src/unity_internals.h`). The Ruby-based test-runner
generator is intentionally not vendored: Zug test files use Unity's
built-in `UNITY_BEGIN`/`UNITY_END` runner style and remain
self-contained.

## Integration notes

* CMake target: `unity` (static library), defined in `CMakeLists.txt`
  next to this file. Tests link against the target; they must never
  reference Unity source paths directly.
* Vendored files are exempt from the project clang-format configuration
  and from project warning flags.

## Updating Unity

1. Download the new release archive from the upstream releases page.
2. Verify its checksum and record it in `VERSION`.
3. Replace `src/unity.c`, `src/unity.h`, `src/unity_internals.h`, and
   `LICENSE.txt` with the upstream copies.
4. Re-apply any local patches from `../patches/` (none today).
5. Rebuild all presets and run the full test suite.

Do not modify vendored files directly. If a change is unavoidable,
follow the patch rules in `../patches/README.md`.
