# Verification guide

Use the [development dependencies](../README.md#development-build-and-verification) for the checks below. Run commands from the repository root as an ordinary user. The test scripts provide their own temporary homes and sessions. The root `./install.sh` changes the real installation.

## Build once for development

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
| C++ formatting and diagnostics | `./scripts/format.sh --check` and `clang-tidy -p build --warnings-as-errors='*' src/*.cpp` | Formatting matches the repository policy and no project warning is promoted to an error. CI uses LLVM 22. |
| Motion, device filtering or compatibility rules | `ctest --test-dir build --output-on-failure --no-tests=error` | Upstream and project tests run, including negative cases and fallback behavior. |
| CLI and systemd behavior | `tests/install.sh` | Reject invalid input, modified library contents and incomplete probes. Verify the offline service definition, rollback, startup marker and uninstall. |
| Root installer and Git updates | `tests/installer.sh` | Install in a throwaway checkout, fast-forward from a local remote, exercise the new installer, force reload failure and verify inode and configuration preservation. |
| GNOME symbols, display signals or package detection | `build/winpointer4linux check` | The build-tree library starts in a private Ubuntu-mode Shell. Five symbol bindings pass and the runtime stays unchanged during the probe. |
| Normal startup after enable | `tests/startup.sh` | A temporary installation creates the preflight marker, starts the Shell and clears the marker after a valid layout. |
| Mixed scaling and relative input | Run the three replays below | Compare both clients against known raw deltas, with and without the adapter. |

For a focused CTest pass, add `-R '^(Motion|Scale|Devices|Compatibility)\.'` to the CTest command.

The installer tests intentionally trigger failures. Inspect the final exit status and the assertion that follows the expected error. In particular, a simulated user manager reload failure is part of rollback coverage.

## Replay input without physical hardware

```bash
WPL_BASELINE=1 tests/headless.sh
tests/headless.sh
WPL_DELAYED_LAYOUT=1 tests/headless.sh
```

The [fixture](../tests/fixture.cpp) supplies a synthetic USB mouse and waits for the input thread to confirm the pointer position. The baseline omits the adapter. Each adapted run compares 4,096 reports per display at 125% and approximately 166.67% against the upstream engine. The delayed run holds a monitor change open for 12 seconds and checks that the startup guard survives until layout recovery.

The [SDL client](../tests/relative.cpp) expects six alternating relative deltas of `(1, 0)` and `(17, 9)` on both Wayland and XWayland. One adapted event deliberately has zero desktop displacement. Its raw relative displacement must still arrive. The harness invokes `tests/mixed.sh` and `tests/relative.sh` inside a private session. Running those helpers separately could target the wrong display.

## Check a GNOME upgrade

1. Compare the service command, package names, library paths and accepted versions in [compatibility.cpp](../src/compatibility.cpp) with the target distribution. Check both accepted and rejected examples in [compatibility_test.cpp](../tests/compatibility_test.cpp).
2. Review function signatures, structure layouts, monitor signals and event lifetime in [adapter.cpp](../src/adapter.cpp). Symbol names alone cannot establish ABI compatibility.
3. Check the version and binding expectations in [check-gnome.sh](../scripts/check-gnome.sh), run the isolated probe, then run the startup and replay scenarios. Preserve the fallback for an unverified environment.
4. When adding support for a new release, update the [CI image and dependencies](../.github/workflows/ci.yml), [file inventory](system-changes.md) and supported versions in both READMEs. Match CI results to the commit and packages actually tested.

## What CI can establish

Pushes, pull requests and manual runs trigger C++ checks and a GNOME 51 job on Ubuntu 26.10. The Monday 04:17 UTC schedule runs the GNOME job against available packages. The C++ job also runs instrumented tests using the [sanitizer commands](../README.md#development-checks).

CI exercises synthetic reports and isolated desktops. Real device classification, Bluetooth reconnects, suspend and resume, physical monitor transitions and individual games require separate observation. For a comparison, keep the hardware DPI, polling rate, speed, EPP and display scales consistent and record which session and device were used.
