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

Run `task test:tsan` for strict Clang ThreadSanitizer acceptance in `build/tsan`.
It runs configuration isolation, lane validation, three independent QtCore controls
and four portable application cases. Each process stops at its first sanitizer
finding. The application runner checks the complete inventory before selecting
a case and rejects skips and missing results. Keep this build separate from ASan/UBSan.

Run `task test:tsan:diagnose` to collect the same selection with
`halt_on_error=0:exitcode=66`. It continues through all cases and fails on findings
or test failures. In `build/tsan/diagnostics/`, start with `summary.log` for CTest
status and report counts, then open each named log for the full stacks.
`stack.log` records the compiler, runtime library paths (including the resolved
Qt version), linked archives and visible TSan symbols. Collection uses Ninja,
ldd and nm. Archive these logs before repeating with another stack.

Compare **both** conflicting accesses and the thread creation stacks. Use the
queued round trip for task snapshots and completion callbacks, the lifecycle
control for directory worker teardown, and the pool control for preview and
finder shutdown. Check application object lifetimes and cancellation separately.
A similar Qt report does not clear an application finding. Missing instrumentation
can hide races and synchronization alike, and symbol counts alone cannot prove
complete instrumentation.

The installed Clang 23.1.7 / Qt 6.12.1 baseline reported races and thread
leaks in every control and application case. QtCore and the installed browser
archives showed no visible TSan symbols. Task and directory worker reads were
paired with creation of queued captures and atomic state. Preview reported
provider job reads against input construction and Qt wait-condition teardown.
Finder reported mutex destruction against a pool wait, also seen in the pool
control. These findings remain unresolved pending an instrumented comparison.

Verify Qt modules, plugins and providers in a separate instrumented development
prefix from the umbrella root. After a clean strict run, use
`ctest --preset tsan --repeat until-fail:10` for repeatability. Preserve any
failing minimal control as an unresolved runtime reproducer.

### Translation catalogs

Install the matching Qt LinguistTools package. For an extracted package, first run `cmake --preset dev -B build/translations -DFILES_TRANSLATIONS=ON -DQt6LinguistTools_DIR=/path/to/lib/cmake/Qt6LinguistTools`. Run `task translations:update` to regenerate `translations/hn-files_en.ts` and review the diff. Run `task translations:check` to extract a fresh template under `build/translations` and compare bytes without editing the tracked file. Extraction sorts messages and omits source locations. Use the same Qt version when comparing catalogs.

The English template records source strings only. Future `translations/hn-files_<locale>.ts` catalogs can be compiled with `cmake --build build/translations --target translations-compile` after configuring with either translation task. The compilation target exists only when additional catalogs are present. No translations are installed, embedded or loaded.
