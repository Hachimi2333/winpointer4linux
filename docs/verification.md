# Verification guide

Run commands from the repository root as an ordinary user. You can build and test a change without installing it. The integration tests use temporary homes and private sessions. The root `./install.sh` changes the real installation.

## Build once for development

Start with the [build prerequisites](../README.md#prerequisites). Install `libgtest-dev` for unit tests. To run the full replay suite on Ubuntu Desktop, install the additional test dependencies before configuring CMake so it can find SDL3.

```bash
sudo apt install --no-install-recommends libgtest-dev libsdl3-dev xwayland libglib2.0-bin x11-utils
```

Initialize the pinned engine. The `dev` workflow configures Ninja, builds the development targets and runs both test suites.

```bash
git submodule update --init --recursive
cmake --workflow --preset dev
```

To run individual steps, use `cmake --preset dev`, `cmake --build --preset dev` and `ctest --preset dev`. Both test presets print failures and treat missing tests as an error.

| [Preset](../CMakePresets.json) | Directory | Purpose |
| --- | --- | --- |
| `dev` | `build/` | RelWithDebInfo, CLI, adapter, test fixtures and `compile_commands.json` |
| `installer` | `build/install/` | RelWithDebInfo with `BUILD_TESTING=OFF`. Building this preset alone installs nothing. |
| `sanitize` | `build/sanitize/` | Only the two unit test targets and their dependencies, with ASan and UBSan |

All three caches live under one `build/` directory. To reset just the development configuration, run `cmake --fresh --preset dev`. Deleting the entire directory clears all three builds and leaves the installed program under `~/.local` intact.

## VS Code

Open the repository root. The [workspace settings](../.vscode/settings.json) select preset mode and disable configuration on open. With [CMake Tools](https://github.com/microsoft/vscode-cmake-tools/blob/main/docs/cmake-presets.md), run **CMake: Select Configure Preset** and choose **Development (RelWithDebInfo)** (`dev`). Run **CMake: Configure** to generate the compilation database, then **CMake: Build**. Use the matching `dev` build and test presets if prompted.

For personal overrides, use the ignored `CMakeUserPresets.json` in the repository root. Give a custom build its own directory under `build/` so it cannot overwrite the shared caches.

## Select checks for the change

| Change | Command | Evidence to look for |
| --- | --- | --- |
| C++ formatting and diagnostics | `./scripts/format.sh --check` and [static analysis](#static-analysis-and-sanitizers) | Formatting matches the repository policy and no project warning is promoted to an error. CI uses LLVM 22. |
| Motion, device filtering or compatibility rules | `ctest --preset dev` | Upstream and project tests run, including negative cases and fallback behavior. |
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
cmake --workflow --preset sanitize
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
