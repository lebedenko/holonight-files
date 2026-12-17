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

#### Reproducing the instrumented comparison

Use a fresh directory under Files' ignored `build/` from the umbrella checkout.
Keep the installed-stack diagnostics in place. Use a second source tree for
the comparison so even the preset's fixed `build/tsan` path is independent.
The following commands assume Bash, Linux, Clang 23.1.7, matching Qt 6.12.1
host tools under `/usr` and the verified Qt submodule archives extracted in
the working directory. Use the SHA-256 files alongside the archives under
`https://download.qt.io/archive/qt/6.12/6.12.1/submodules/`.

```sh
export CC=clang CXX=clang++
p=$PWD/prefix
flags='-O1 -gline-tables-only -DNDEBUG -fsanitize=thread'
common=(-G Ninja -DCMAKE_INSTALL_PREFIX="$p" -DCMAKE_PREFIX_PATH="$p"
        -DQT_HOST_PATH=/usr -DQT_FORCE_FIND_TOOLS=ON -DCMAKE_BUILD_TYPE=Release
        -DCMAKE_CXX_FLAGS_RELEASE="$flags" -DCMAKE_C_FLAGS_RELEASE="$flags")
for m in qtbase qtsvg qtshadertools qtdeclarative; do
    cmake -S "$m-everywhere-src-6.12.1" -B "$m" "${common[@]}" \
        -DFEATURE_sanitize_thread=ON -DQT_BUILD_TOOLS_BY_DEFAULT=OFF \
        -DQT_BUILD_TESTS=OFF -DQT_BUILD_EXAMPLES=OFF -DQT_BUILD_BENCHMARKS=OFF \
        -DFEATURE_opengl=ON -DFEATURE_opengl_desktop=ON -DFEATURE_xcb=OFF \
        -DFEATURE_egl=OFF -DFEATURE_vulkan=OFF -DFEATURE_qml_jit=OFF \
        -DFEATURE_sql=OFF -DFEATURE_printsupport=OFF || exit 1
    cmake --build "$m" && cmake --install "$m" || exit 1
done
```

Keep host Qt tools on their normal library path during builds. The smoke
binary needs OpenGL even when running offscreen. Build shared QMarkdown
1.18.0 (`84902ad`) first, then the sources cached by standalone acceptance
under `build/sources/<name>-<revision>` in `scripts/ci/providers.json` order.
Use the same `common` arguments, `-DCMAKE_INSTALL_LIBDIR=lib`,
`-DQML_IMPORT_PATH="$p/lib/qt6/qml;$p/qml"`, and the options in
`scripts/ci/providers.py`. Disable the optional System Services compositor
and HoloNight Qt Wayland component with `-DBUILD_COMPOSITOR=OFF` and
`-DBUILD_WAYLAND=OFF` respectively. Build and install each before the next.

For Images, first build `holonight-images-helper` separately against host Qt
with `-DHOLONIGHT_IMAGES_ISOLATED=ON -DBUILD_TESTING=OFF`. Run the provider's
`scripts/prepare-isolated-runtime.py --helper "$helper" --plugins /usr/lib/qt6/plugins --output "$bundle"`
with absolute paths. In a disposable source copy only, replace the helper's
`add_executable` and `target_link_libraries` in `cmake/Isolated.cmake` with
`configure_file("${HOST_HELPER}" "${CMAKE_CURRENT_BINARY_DIR}/holonight-images-helper" COPYONLY)`.
Configure the instrumented client with isolation on,
`-DHOST_HELPER="$helper" -DHOLONIGHT_IMAGES_RUNTIME_BUNDLE="$bundle"`.
Keep the install script unchanged. It compares helper hashes and runs the
helper's inventory verification before installing the bundle.

From the same working directory, with `files` a fresh copy of the Files source,
run the following. Use RPATH so host build tools never load sanitized Qt.

```sh
export CMAKE_PREFIX_PATH="$p" QT_PLUGIN_PATH="$p/plugins"
export QML_IMPORT_PATH="$p/lib/qt6/qml:$p/qml"
export QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software
cd files
cmake --preset tsan -DCMAKE_PREFIX_PATH="$p" -DQT_HOST_PATH=/usr \
    -DQT_FORCE_FIND_TOOLS=ON -DCMAKE_BUILD_RPATH="$p/lib" \
    -DCMAKE_EXE_LINKER_FLAGS=-Wl,--disable-new-dtags
cmake --build --preset tsan
QT_DEBUG_PLUGINS=1 QML_IMPORT_TRACE=1 python3 scripts/diagnose-tsan.py
task test:tsan
```

Check `stack.log` for prefix paths, including the archives from Ninja's link
command. Check the per-case plugin traces and use `nm -D` on loaded plugins
and QMarkdown to confirm references to `__tsan_*`. The comparison resolved
Qt, QMarkdown and HoloNight libraries and the offscreen platform plugin from
the prefix. The selected cases do not exercise every installed QML plugin.

#### Clang 23.1.7 and Qt 6.12.1 results

| Case | Installed data-race reports | Instrumented data-race reports | Instrumented thread leaks |
| --- | ---: | ---: | ---: |
| Queued round trip | 4 | 0 | 1 |
| Worker lifecycle | 5 | 0 | 1 |
| Pool shutdown | 1 | 0 | 1 |
| TaskManager prompt cancellation | 15 | 0 | 1 |
| PreviewService close and reopen | 11 | 0 | 2 |
| DirectoryModel destruction | 9 | 0 | 1 |
| PathFinderModel shutdown | 1 | 0 | 1 |

The installed runs paired queued reads with capture construction in the
round trip, lifecycle, task snapshots and directory cancellation state.
Preview job reads conflicted with input construction. Pool, preview and
finder reports also implicated wait-condition teardown. None recurred with
instrumentation. TaskManager and DirectoryModel cancel and wait for their
own threads at destruction. Preview's two creation stacks lead to the
service thread and its session pool, both of which wait during teardown.
Finder drains its pools and rejects late results. All four test bodies passed
before sanitizer exit. No Files-owned race or lifetime defect was confirmed.

**Strict TSan remains unresolved.** Configuration isolation and lane validation
passed. All seven threaded cases failed on finished threads created through
`QThread::start`. This Qt build has `FEATURE_pthread_clockjoin=ON`. A separate
diagnostic trace forwarding `pthread_clockjoin_np` to libc recorded successful
joins in all seven cases. Clang's TSan executable exposes interceptors for
`pthread_join` and `pthread_timedjoin_np`, but leaves `pthread_clockjoin_np`
as an unresolved dynamic import. Reproduce without Qt from Files' root:

```sh
clang++ -g -pthread -fsanitize=thread tooling/tsan_clockjoin.cpp -o build/join
build/join
build/join timed
nm -D build/join | grep -E 'pthread_(clockjoin_np|timedjoin_np|join)'
```

Both joins returned zero. The ordinary join exited successfully and the
clock-based join reported a thread leak and exited 66. Retest with a runtime
that recognizes this join. Keep the controls, application cases and leak
detection enabled. Run `ctest --preset tsan --repeat until-fail:10` only
after strict acceptance passes.

#### Files verification with the updated preview providers

Standalone `task check` passed with File Browser `ac4f0bd`, Thumbnails
`d62a25c` and Images `d572490`, including 24 tests, formatting, clang-tidy,
QML checks and REUSE. Native CTest passed 24/24 and ASan/UBSan passed 23/23.
The isolated selection retained its 122/122 result for unchanged runtime
inputs. The rebuilt preview lab passed the offscreen observer check with 27
valid events. Coverage passed 24/24 and reported 91.08% production C++ line
coverage. The 145-string English catalog matched the fresh extraction.

### Translation catalogs

Install the matching Qt LinguistTools package. For an extracted package, first run `cmake --preset dev -B build/translations -DFILES_TRANSLATIONS=ON -DQt6LinguistTools_DIR=/path/to/lib/cmake/Qt6LinguistTools`. Run `task translations:update` to regenerate `translations/hn-files_en.ts` and review the diff. Run `task translations:check` to extract a fresh template under `build/translations` and compare bytes without editing the tracked file. Extraction sorts messages and omits source locations. Use the same Qt version when comparing catalogs.

The English template records source strings only. Future `translations/hn-files_<locale>.ts` catalogs can be compiled with `cmake --build build/translations --target translations-compile` after configuring with either translation task. The compilation target exists only when additional catalogs are present. No translations are installed, embedded or loaded.
