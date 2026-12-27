# Working on WinPointer4Linux

This guide applies to the whole repository. The adapter runs inside GNOME Shell on Ubuntu 26.10 amd64, GNOME Shell and Mutter 51, Wayland. A bad startup path can end a desktop session.

## Before editing

- Check `git status --short --branch` and the relevant diffs. Preserve changes already in the working tree.
- Read the [architecture](docs/architecture.md) for motion or ABI work and the [system changes](docs/system-changes.md) for installation or login changes.
- Write project documentation in English. Keep [README.md](README.md) and [README.zh-CN.md](README.zh-CN.md) in sync for user-facing changes. Respond to the user in their language.
- Ask before installing packages on the user's computer. Respect the requested test environment. Use the isolated tests or GitHub Actions for checks that would otherwise touch the user's installation.
- Keep the active desktop intact. Never restart GNOME Shell in a live Wayland session or set a global `LD_PRELOAD`. Only change the real installation or login settings when the user asks for that operation. Even `--preflight` creates a startup marker on success.

## Code ownership and invariants

| Area | Start here | Preserve |
| --- | --- | --- |
| Motion and scaling | [src/motion.cpp](src/motion.cpp) | Apply the engine once per accepted report, using the starting display's DPI. Split the output at display boundaries. Native fallback must preserve engine state. |
| GNOME integration | [src/adapter.cpp](src/adapter.cpp), [src/exports.map](src/exports.map) | Publish layouts from the main thread. Cache both axes per event on the input thread. Clear the event cache on destruction and device classification on removal. Leave unaccelerated reads with libinput. |
| Settings and devices | [src/config.cpp](src/config.cpp), [config.example.ini](config.example.ini) | Parse complete integer speeds from 1 to 20. Exclusions win. An inclusion cannot bypass device class or bus checks. |
| Login and compatibility | [src/cli.cpp](src/cli.cpp), [src/compatibility.cpp](src/compatibility.cpp), [scripts/check-gnome.sh](scripts/check-gnome.sh) | Keep `check` free of persistent login changes. Only record a tested runtime after the isolated probe and systemd reload succeed. Fall back to native motion on mismatches or pending startup. |
| Installation | [install.sh](install.sh), [CMakeLists.txt](CMakeLists.txt) | Preserve user settings and modified drop-ins. Stage replacements and keep the original inodes for rollback. Avoid overwriting a mapped shared library in place. |

The pointer engine is pinned as a submodule at `third_party/windows-pointer-linux`. Keep ordinary adapter changes and formatting outside it. When deliberately updating the pin, review motion regressions, the gitlink, license installation and version references in the documentation.

## Style and build

- Use C++23, Allman braces, literal tabs for indentation and continuation, a tab width of 4 and a 100-column limit. Follow [.clang-format](.clang-format) and [.editorconfig](.editorconfig). Use tabs for Bash and CMake indentation and spaces for YAML.
- `./scripts/format.sh` rewrites all C++ sources and headers under `src/` and `tests/`. For focused edits, use `clang-format -i --style=file <file>` and review the diff.
- Use one top-level `build/` directory. The development build and `compile_commands.json` live directly there. Keep installer and sanitizer caches in `build/install/` and `build/sanitize/`. Keep generated files out of commits.

Run development commands from the repository root. Initialize missing submodules with `git submodule update --init --recursive`.

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo \
	-DCMAKE_EXPORT_COMPILE_COMMANDS=ON
cmake --build build
ctest --test-dir build --no-tests=error --output-on-failure
```

## Verification and handoff

- Choose checks using the [verification guide](docs/verification.md). Add regression coverage for fixes. Investigate failures before changing assertions, warning policy or supported GNOME versions.
- Use `tests/install.sh` for the CLI and `tests/installer.sh` for the root installer. Preserve temporary homes, private runtime directories and offline systemd behavior. Only run `tests/mixed.sh` and `tests/relative.sh` through the isolated `tests/headless.sh` harness.
- Update the [system changes inventory](docs/system-changes.md) and relevant tests whenever paths, cleanup, rollback or preload scope change.
- Review the diff and run `git diff --check`. Report what ran, what remains unverified and whether the user's installed copy changed. Match CI results to the exact commit. Distinguish headless replay from physical mouse testing.
