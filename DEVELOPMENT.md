# Development

Before changing file listings and navigation, read the umbrella theme usage rules
([coordinated checkout](../docs/design/theme-usage.md) · [standalone](https://github.com/lebedenko/holonight/blob/main/docs/design/theme-usage.md)).

`task build` and `task test` call CMake and CTest directly. Install dependencies first;
CMake reports missing packages and never downloads them. Use `cmake --preset dev
-DCMAKE_PREFIX_PATH=/path/to/prefix` for an additional installed provider prefix.
The development preset enables tests; `release` stages optimized builds.
clangd uses `build/dev/compile_commands.json`.

For local acceptance, run `task test`, `task check`, `task test:asan` and
`task test:isolated` sequentially. See CONTRIBUTING.md for the isolated runtime
arguments. Run coverage separately. Concurrent builds can exhaust the 180-second
`files-smoke` timeout. To investigate a slow run, finish `task build` first, then
run `ctest --preset dev -R '^files-smoke$' -V` for suite and case timings.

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

Counts are **data races / thread leaks**. The last two columns use the
same instrumented prefix. Only the last uses the backported runtime.

| Case | Installed | Instrumented | Instrumented + backport |
| --- | ---: | ---: | ---: |
| Queued round trip | 4 / 1 | 0 / 1 | 0 / 0 |
| Worker lifecycle | 5 / 1 | 0 / 1 | 0 / 0 |
| Pool shutdown | 1 / 1 | 0 / 1 | 0 / 0 |
| TaskManager prompt cancellation | 15 / 1 | 0 / 1 | 0 / 0 |
| PreviewService close and reopen | 11 / 2 | 0 / 2 | 0 / 0 |
| DirectoryModel destruction | 9 / 1 | 0 / 1 | 0 / 0 |
| PathFinderModel shutdown | 1 / 1 | 0 / 1 | 0 / 0 |

The installed runs paired queued reads with capture construction in the
round trip, lifecycle, task snapshots and directory cancellation state.
Preview job reads conflicted with input construction. Pool, preview and
finder reports also implicated wait-condition teardown. None recurred with
instrumentation. TaskManager and DirectoryModel cancel and wait for their
own threads at destruction. Preview's two creation stacks lead to the
service thread and its session pool, both of which wait during teardown.
Finder drains its pools and rejects late results. All four test bodies passed
before sanitizer exit. No Files-owned race or lifetime defect was confirmed.

With the stock runtime, configuration isolation and lane validation passed.
All seven threaded cases failed on finished threads created through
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
clock-based join reported a thread leak and exited 66. Without the interceptor,
TSan never records the successful join and still counts the thread as joinable.
[LLVM commit 60cd43d2](https://github.com/llvm/llvm-project/commit/60cd43d2cecff2b9ca9bf6c45bccadb878f545d7)
records the join on success and restores the thread ID on timeout or other
failure. Its Linux regression covers synchronization and ID reuse on both
realtime and monotonic clocks.

#### Local compiler-rt backport for x86-64 Linux

Start in Files with the instrumented prefix above. Use a fresh ignored
directory for each comparison. This example uses Bash, glibc 2.31 or newer
and matching Clang and llvm-config 23.1.7. Only the patch context differs
around the newer C11 interceptors and glibc test versions. Because Git must
relax context matching, verify the patched source before building.

```sh
set -e
p=$PWD/build/instrumented/prefix
mkdir build/clockjoin
mkdir build/clockjoin/{files,src}
git archive HEAD | tar -x -C build/clockjoin/files
cd build/clockjoin
repo=https://github.com/llvm/llvm-project
curl -fLsS "$repo/releases/download/llvmorg-23.1.7/llvm-project-23.1.7.src.tar.xz" -o llvm.tar.xz
curl -fLsS "$repo/commit/60cd43d2cecff2b9ca9bf6c45bccadb878f545d7.patch" -o join.patch
echo 'dad1251bcc0b96000c6dc68097b571b7de9794cb77c30c0adbd35d297de6923c  llvm.tar.xz' | sha256sum -c
tar -xf llvm.tar.xz -C src --strip-components=1 llvm-project-23.1.7.src/{compiler-rt,cmake,llvm/cmake,llvm/include}
(cd src && GIT_CEILING_DIRECTORIES="$OLDPWD" git apply --no-index -C0 ../join.patch)
sha256sum -c <<'HASHES'
6101fe2500ee1d509d49aad7d8f8333f3167a7b9fd9db2fdb4104f7d0f53c0a7  src/compiler-rt/lib/tsan/rtl/tsan_interceptors_posix.cpp
e5bf582ad99becbe799cda58a907bc6893f237f59194c2f1ccc623c55596290b  src/compiler-rt/test/lit.common.cfg.py
e7c2b6dab8ed5106a397bbb74197d5bdfc07396929d416dcb7afc254cc02bd6e  src/compiler-rt/test/tsan/Linux/thread_clockjoin.c
HASHES
CC=clang CXX=clang++ cmake -S src/compiler-rt -B rt -G Ninja \
    -DCMAKE_BUILD_TYPE=Release -DLLVM_CMAKE_DIR="$(llvm-config --cmakedir)" \
    -DCOMPILER_RT_SANITIZERS_TO_BUILD=tsan -DCOMPILER_RT_BUILD_BUILTINS=OFF \
    -DCOMPILER_RT_BUILD_XRAY=OFF -DCOMPILER_RT_BUILD_LIBFUZZER=OFF \
    -DCOMPILER_RT_BUILD_PROFILE=OFF -DCOMPILER_RT_BUILD_MEMPROF=OFF \
    -DCOMPILER_RT_BUILD_ORC=OFF
ninja -C rt tsan
r=$PWD/resource
mkdir -p "$r/lib"
ln -s "$(clang -print-resource-dir)/include" "$r/include"
ln -s "$PWD/rt/lib/linux" "$r/lib/linux"
sha256sum llvm.tar.xz join.patch rt/lib/linux/*tsan* > SHA256SUMS
```

Validate independently before testing Files. The first two runs must return
zero and the upstream regression must print `PASS` without sanitizer reports.
The last two runs must each exit 66 with the indicated finding.

```sh
flags=(-resource-dir="$r" -g -O1 -pthread -fsanitize=thread -Wl,-t)
clang++ "${flags[@]}" files/tooling/tsan_clockjoin.cpp -o join
clang "${flags[@]}" -Isrc/compiler-rt/test src/compiler-rt/test/tsan/Linux/thread_clockjoin.c -o upstream
cat > negative.cpp <<'CPP'
#include <pthread.h>
#include <cassert>
volatile int shared;
int main(int argc, char**) {
  pthread_t t;
  assert(!pthread_create(&t, nullptr, [](void*) -> void* {
    shared = 1;
    return nullptr;
  }, nullptr));
  if (argc > 1) {
    shared = 2;
    assert(!pthread_join(t, nullptr));
  }
}
CPP
clang++ "${flags[@]}" negative.cpp -o negative
./join
./join timed
./upstream
if ./negative >leak.log 2>&1; then exit 1; else test $? = 66; fi
grep 'WARNING: ThreadSanitizer: thread leak' leak.log
if ./negative race >race.log 2>&1; then exit 1; else test $? = 66; fi
grep 'WARNING: ThreadSanitizer: data race' race.log
```

Keep the host tools on their usual library path. Pass the resource directory
at executable link time so the preset can keep its compiler and compile flags.
Check the linker trace for both TSan archives under `resource/lib/linux` and
verify that each executable defines the interceptor.

```sh
export CMAKE_PREFIX_PATH="$p" QT_PLUGIN_PATH="$p/plugins"
export QML_IMPORT_PATH="$p/lib/qt6/qml:$p/qml"
export QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software
cd files
cmake --preset tsan -DCMAKE_PREFIX_PATH="$p" -DQT_HOST_PATH=/usr \
    -DQT_FORCE_FIND_TOOLS=ON -DCMAKE_BUILD_RPATH="$p/lib" \
    -DCMAKE_EXE_LINKER_FLAGS="-resource-dir=$r -Wl,--disable-new-dtags,-t"
cmake --build --preset tsan >../build.log 2>&1
grep 'resource/lib/linux/libclang_rt.tsan' ../build.log
for exe in ../{join,upstream,negative} build/tsan/tests/{files-smoke,files-tsan-controls}; do
    nm -D "$exe" | grep ' T ___interceptor_pthread_clockjoin_np'
done
QT_DEBUG_PLUGINS=1 QML_IMPORT_TRACE=1 python3 scripts/diagnose-tsan.py
task test:tsan
ctest --preset tsan --repeat until-fail:10
```

**Strict acceptance passed with the instrumented prefix and backport.**
At Files `2d50b7e`, diagnostics and strict CTest each passed 9/9. The repeat
gate then passed all 90 executions, ten per case, with zero findings.
Both join controls and LLVM's regression passed. The deliberate leak and
race each reported the expected finding and exited 66. Linker traces and
dynamic symbols confirmed the local runtime in both test binaries. The
provider archives, Qt, QMarkdown and offscreen plugin resolved from the
instrumented prefix. Host moc and qmlcachegen came from `/usr/lib/qt6`.

To retire the backport, use a packaged Clang and compiler-rt containing
the interceptor. Repeat the controls without `-resource-dir` and verify the
packaged archives and interceptor. Use a fresh Files tree with the same
instrumented prefix and omit `-resource-dir` from the linker flags too.
Retire the override once diagnostics, strict acceptance and then the repeat
gate pass. Keep thread leak detection enabled throughout.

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
