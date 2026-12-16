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
