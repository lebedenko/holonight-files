# Development

`task build` and `task test` call CMake and CTest directly. Install dependencies first;
CMake reports missing packages and never downloads them. Use `cmake --preset dev
-DCMAKE_PREFIX_PATH=/path/to/prefix` for an additional installed provider prefix.
The development preset enables tests; `release` stages optimized builds.
clangd uses `build/dev/compile_commands.json`.

`task run` builds and launches through `build/<preset>/run-files`, which uses the
QML provider paths configured by CMake, matching tooling and tests. Pass application
arguments with `task run CLI_ARGS='/path/to/folder'`. Directly launching the build
binary requires setting `QML_IMPORT_PATH` yourself when using a development prefix.

Builds enable `-Wall -Wextra -Wpedantic` and related warnings for GCC and Clang. Local
builds only report them; `task check` configures with `CMAKE_COMPILE_WARNING_AS_ERROR=ON`,
so keep hand-written sources warning-free.

`task test:asan` builds `build/asan` with AddressSanitizer and UndefinedBehaviorSanitizer
and scales explicit CTest timeouts and the test lane and configuration isolation
subprocess timeouts by five. Any memory error or undefined
behavior aborts the test. The memory benchmark is excluded: its 1 GiB address-space limit
cannot hold ASan's shadow memory. Leak detection is off because Qt, QML and HarfBuzz keep
caches alive at exit. To check for leaks, exclude the memory benchmark explicitly
and ignore Qt-internal stacks.

```sh
ASAN_OPTIONS=detect_leaks=1 ctest --test-dir build/asan -E '^files-memory-benchmark$'
```

`task format` uses the pinned image. `task check` is the acceptance gate: fresh provider
builds, build, tests, format, static analysis, applicable QML checks and REUSE.
`task check:integration` adds Release staging and project runtime checks. GitHub invokes
the same launcher with `integration`; no additional validation is hidden in the workflow.
The only host launcher prerequisites are Python 3, Git, tar and Docker, plus Task for aliases.
Builds and clang-tidy use all available CPUs by default (`nproc` inside the container).
Set `JOBS=4 task check` to override the job count. Native component builds use Ninja
defaults; use `CMAKE_BUILD_PARALLEL_LEVEL=4 task build` to limit those.
Image, tool versions and the selected job count appear in the acceptance log. Logs and fresh builds stay under
ignored `build/acceptance/`; downloaded sources are reused under `build/sources/`.

Standalone checks automatically acquire the exact sources in `scripts/ci/providers.json`.
For simultaneous provider/consumer development, explicitly run
`task check -- --siblings /path/to/umbrella`. This uses current sibling files, including
edits. Final umbrella integration uses its gitlinks; never substitute sibling mode for it.
Provider sources are built with ordinary CMake into a disposable prefix. QMarkdown is
an independently installed package in the shared image and is not owned by our installer.

Routine fixes need tests and a commit explanation. Substantial designs use one SDD;
cross-project work uses one umbrella contract note. Keep execution logs out of Git.

Filesystem namespace integration runs in a dedicated container as the calling user's
UID with only `SYS_ADMIN`, allowing namespace creation without installing a host
AppArmor profile. The ordinary permission tests run without that capability.

## Optional local checks

These tasks use separate build trees. Normal development, ASan/UBSan and container acceptance do not require any of these tools.

### C++ coverage

Use a matching Clang, llvm-profdata and llvm-cov on PATH and run `task test:coverage`. The task runs the portable CTest suite, merges fresh per-process profiles and reports Files production C++ under `apps/files`. It includes the application and test executables so different instantiations of the same code contribute to one report. The explicit source list excludes tests, generated Qt code and installed providers. QML is outside this metric.

Read `build/coverage/coverage.txt` for the summary and `build/coverage/html/index.html` for annotated sources. Each successful run produces a local baseline. No threshold is enforced. Compare results with the same toolchain, provider versions and test lanes.

### ThreadSanitizer

Run `task test:tsan` with Clang and its ThreadSanitizer runtime. The `tsan` preset builds files-smoke in `build/tsan` and runs configuration isolation, lane validation and selected portable cases for task cancellation, stale text requests, directory worker destruction and finder shutdown. The lane runner checks the entire inventory before narrowing the selection. A missing case, skip, sanitizer finding or failed process fails the check. Inspect `build/tsan/Testing/Temporary/LastTest.log` for diagnostics.

TSan is separate from ASan/UBSan. Installed Qt and provider binaries are normally uninstrumented. Their internal races can be invisible and their synchronization may be absent from a reported stack. Investigate reports before drawing conclusions.

### Translation catalogs

Install the matching Qt LinguistTools package. For an extracted package, first run `cmake --preset dev -B build/translations -DFILES_TRANSLATIONS=ON -DQt6LinguistTools_DIR=/path/to/lib/cmake/Qt6LinguistTools`. Run `task translations:update` to regenerate `translations/hn-files_en.ts` and review the diff. Run `task translations:check` to extract a fresh template under `build/translations` and compare bytes without editing the tracked file. Extraction sorts messages and omits source locations. Use the same Qt version when comparing catalogs.

The English template records source strings only. Future `translations/hn-files_<locale>.ts` catalogs can be compiled with `cmake --build build/translations --target translations-compile` after configuring with either translation task. The compilation target exists only when additional catalogs are present. No translations are installed, embedded or loaded.
