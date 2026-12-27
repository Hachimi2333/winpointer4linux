# Verification guide

Run commands from the repository root as an ordinary user. You can build and test a change without installing it. The integration tests use temporary homes and private sessions. The root `./install.sh` changes the real installation.

## Build once for development

Start with the [build prerequisites](../README.md#prerequisites). Install `libgtest-dev` for unit tests. To run the full replay suite on Ubuntu Desktop, install the additional test dependencies before configuring CMake so it can find SDL3.

```bash
sudo apt install --no-install-recommends libgtest-dev libsdl3-dev xwayland libglib2.0-bin x11-utils
```

Initialize the pinned engine, build the development targets and run both test suites.

```bash
git submodule update --init --recursive
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo \
	-DCMAKE_EXPORT_COMPILE_COMMANDS=ON
cmake --build build
ctest --test-dir build --no-tests=error --output-on-failure
```

| Directory | Purpose |
| --- | --- |
| `build/` | Normal development build, CTest discovery, CLI, adapter, test fixtures and `compile_commands.json` |
| `build/install/` | Installer's independent CMake cache with `BUILD_TESTING=OFF` |
| `build/sanitize/` | Instrumented tests with ASan and UBSan, isolated from the normal binaries |

All three live under the same top-level directory. CMake caches contain absolute paths. When changing the layout, regenerate the affected build from source instead of moving the cache. Cleaning generated files in this checkout leaves the installed program under `~/.local` intact.

## Select checks for the change

| Change | Command | Evidence to look for |
| --- | --- | --- |
| C++ formatting and diagnostics | `./scripts/format.sh --check` and [static analysis](#static-analysis-and-sanitizers) | Formatting matches the repository policy and no project warning is promoted to an error. CI uses LLVM 22. |
| Motion, device filtering or compatibility rules | `ctest --test-dir build --output-on-failure --no-tests=error` | Upstream and project tests run, including negative cases and fallback behavior. |
| CLI and systemd behavior | `tests/install.sh` | Reject invalid input, modified library contents and incomplete probes. Verify the offline service definition, rollback, startup marker and uninstall. |
| Root installer and Git updates | `tests/installer.sh` | Install in a throwaway checkout, fast-forward from a local remote, exercise the new installer, force reload failure and verify inode and configuration preservation. |
| GNOME symbols, display signals or package detection | `build/winpointer4linux check` | The build-tree library starts in a private Ubuntu-mode Shell. Five symbol bindings pass and the runtime stays unchanged during the probe. |
| Normal startup after enable | `tests/startup.sh` | A temporary installation creates the preflight marker, starts the Shell and clears the marker after a valid layout. |
| Mixed scaling and relative input | Run the three replays below | Compare both clients against known raw deltas, with and without the adapter. |

For a focused CTest pass, add `-R '^(Motion|Scale|Devices|Compatibility)\.'` to the CTest command.

The installer tests intentionally trigger failures, including a simulated user manager reload failure. Check the assertion following the expected error and the script's final exit status.

## Static analysis and sanitizers

On Ubuntu, install optional tooling with `sudo apt install clang-format clang-tidy clangd`. Both `clang-tidy` and `clangd` read `build/compile_commands.json`. The `clangd` option below skips a clangd 22 refactoring self-test that cannot expand certain function pointer types. It still checks compilation flags, syntax and indexing.

```bash
clang-tidy -p build --warnings-as-errors='*' src/*.cpp
clangd --check=src/adapter.cpp --compile-commands-dir=build --tweaks=-ExpandDeducedType
```

Run AddressSanitizer and UndefinedBehaviorSanitizer on the two test targets. Keep these flags out of the library loaded by GNOME Shell.

```bash
cmake -S . -B build/sanitize -G Ninja \
	-DCMAKE_CXX_FLAGS='-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer'
cmake --build build/sanitize --target motion_test windows_pointer_engine_test
ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=halt_on_error=1 \
	ctest --test-dir build/sanitize --no-tests=error --output-on-failure
```

## Replay input without physical hardware

```bash
WPL_BASELINE=1 tests/headless.sh
tests/headless.sh
WPL_DELAYED_LAYOUT=1 tests/headless.sh
```

The [test fixture](../tests/fixture.cpp) supplies a synthetic USB mouse and waits for Mutter's input thread to confirm the pointer position. It runs only in the isolated Shell and is never installed.

| Run | What it checks |
| --- | --- |
| Baseline | The native session delivers the expected relative input with the adapter absent. |
| Adapted | The fixture compares 8,192 reports against the upstream engine, 4,096 each at 125% and approximately 166.67% scaling. It repeats axis reads, reuses an event address and simulates device removal. |
| Delayed layout | The fixture emits `monitors-changing` and waits 12 seconds before applying the mixed layout. The marker must survive the first startup check and clear after layout recovery. The adapted replay runs again. |

In each run the [SDL client](../tests/relative.cpp) expects six alternating relative deltas of `(1, 0)` and `(17, 9)` on Wayland with two displays and XWayland with one. One adapted event deliberately has zero desktop displacement. Its raw relative displacement must still arrive. Run `tests/mixed.sh` and `tests/relative.sh` only through [the headless harness](../tests/headless.sh), which selects the isolated displays.

## Check a GNOME upgrade

1. Compare the service command, package names, library paths and accepted versions in [compatibility.cpp](../src/compatibility.cpp) with the target distribution. Check both accepted and rejected examples in [compatibility_test.cpp](../tests/compatibility_test.cpp).
2. Review function signatures, structure layouts, monitor signals and event lifetime in [adapter.cpp](../src/adapter.cpp). Symbol names alone cannot establish ABI compatibility.
3. Check the version and binding expectations in [check-gnome.sh](../scripts/check-gnome.sh), run the isolated probe, then run the startup and replay scenarios. Preserve the fallback for an unverified environment.
4. When adding support for a new release, update the [CI image and dependencies](../.github/workflows/ci.yml), [file inventory](system-changes.md) and supported versions in both READMEs. Match CI results to the commit and packages actually tested.

## What CI can establish

On pushes, pull requests and manual runs, [GitHub Actions](../.github/workflows/ci.yml) checks formatting, Bash syntax, compilation, CTest, clang-tidy and sanitizers. A second job runs the isolated GNOME 51 checks as an unprivileged user on Ubuntu 26.10. On Mondays at 04:17 UTC only the GNOME job runs, testing the packages available that week.

## Historical validation

The original local run **predates the v2 runtime checks**. It used Ubuntu 26.10 amd64, GNOME Shell and Mutter 51.0, Wayland, libinput 1.31.3, GCC 15.3 and `org.gnome.Shell@ubuntu.service`. For current results, find the relevant commit in [CI runs](https://github.com/Hachimi2333/winpointer4linux/actions/workflows/ci.yml).

- All 28 tests at the time (18 upstream and 10 project tests) passed in both normal and instrumented builds.
- The isolated Ubuntu Shell resolved the [five expected bindings](architecture.md#why-the-adapter-runs-inside-gnome-shell). Mixed-scale replay, delayed layout recovery and the temporary installation and recovery tests passed.
- The native and adapted sessions delivered the same tested relative deltas to both SDL clients. Both sessions logged a GObject warning at client exit. The private session bus also lacked desktop services such as CalendarServer.

## Checks on a real desktop

Record the session, mouse, hardware DPI, polling rate, speed, EPP setting and display scales. Keep them consistent across comparisons. Check slow text selection, a fast sweep, repeated crossings in both directions and turning in a game. After a fresh login, Bluetooth reconnect or suspend and resume, use [the diagnostic commands](troubleshooting.md#check-the-current-state) to confirm device classification and library loading.

For applications requesting unaccelerated input, compare the delivered displacement with a native session under the same conditions. GNOME and XWayland can combine events or transform coordinates. A matching displacement does not imply that every hardware report reaches the application as a separate event.
