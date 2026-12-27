# Contributing to WinPointer4Linux

You can help by reporting a device that behaves unexpectedly, reproducing a GNOME regression, improving the documentation or submitting a patch. You can build and test the adapter without changing your login settings.

## Report a problem

Search [existing issues](https://github.com/Hachimi2333/winpointer4linux/issues) for the same symptom. If you open a new issue, include the smallest sequence of steps that reproduces it, what you expected and what happened instead.

| Symptom | Details that help reproduce it |
| --- | --- |
| Pointer speed or distance is wrong | Mouse model and connection, speed setting, Enhance Pointer Precision (EPP) setting, display scales, starting display and direction of travel. Mention whether the problem affects desktop motion or an application's relative input. |
| A device is skipped | Its classification in `~/.local/bin/winpointer4linux devices` and any relevant `include` or `exclude` entries. |
| Login or upgrade problem | Ubuntu, GNOME Shell, Mutter and libinput versions, the last working revision if known, and the relevant [status or journal lines](docs/troubleshooting.md#check-the-current-state). |
| Build or test failure | Commit SHA, compiler version, command that failed and the first relevant error. Link the failing CI job if available. |

Review diagnostic output before posting it. Remove personal paths, unrelated device IDs and unrelated log entries. If login fails, follow the [recovery guide](docs/troubleshooting.md#recovering-from-a-failed-login) before trying to reproduce the failure again.

## Work on a change

1. Fork the repository, clone your fork and create a focused branch from `main`. For an existing checkout, check `git status --short --branch` before editing.
2. For code changes, follow the [development build instructions](docs/verification.md#build-once-for-development) to initialize the pinned submodule, build under `build/` and run CTest. For documentation edits, skip to the [link and diff checks](#open-a-pull-request).
3. For a bug fix, add a test that fails on the original behavior. For example, a change to event caching should show that reading the same axis twice leaves the next report's fractional remainder unchanged.

**Keep your desktop running.** The adapter shares the GNOME Shell process. Use the [isolated checks](docs/verification.md#select-checks-for-the-change) for integration work. Never restart GNOME Shell in a live Wayland session or set a global `LD_PRELOAD`. The root installer changes your real installation, and running `--preflight` by hand can create a startup marker.

## Code and documentation

- Use C++23, Allman braces and literal tabs for indentation and continuation. Set tab width to 4 and keep lines within 100 columns. Use tabs in Bash and CMake and spaces in YAML. See [.clang-format](.clang-format) and [.editorconfig](.editorconfig).
- Format individual files with `clang-format -i --style=file <file>`. Run `./scripts/format.sh` to format all `.cpp` and `.hpp` files under `src/` and `tests/`, or `./scripts/format.sh --check` to check without rewriting. Both commands work before configuring CMake. The equivalent CMake targets are `format` and `format-check`.
- Keep the engine submodule pinned unless the change specifically updates it. For a pin update, explain the upstream change, check [motion behavior](docs/architecture.md), verify the installed license copy and update version references.
- Write documentation in English. Keep the [English](README.md) and [Chinese](README.zh-CN.md) READMEs in sync for user-facing changes. Link to the relevant [guide](docs/README.md) instead of copying long procedures. Update the [file inventory](docs/system-changes.md) for changes to paths, preload scope, rollback or cleanup.

## Open a pull request

Review `git diff` and `git diff --cached`. Run `git diff --check` and `git diff --cached --check`. Check changed Markdown links and heading anchors, including links from other files to sections you moved. Leave generated files, personal settings and diagnostic logs out of the commit.

Push the branch to your fork and open a pull request against `main`. Include the following in the description.

- Explain the **problem and change** using the observable behavior before and after the patch. Link any related issue.
- Describe **how you verified the change**. List the commands, results and any checks you could not run. Distinguish synthetic replay from physical mouse testing. For a GNOME change, include the [upgrade checks](docs/verification.md#check-a-gnome-upgrade) that apply.
- Describe the **impact on users**, including changes to login behavior, configuration, installed files or recovery steps. For a motion change, cover both desktop and unaccelerated input.

Review the [CI results](https://github.com/Hachimi2333/winpointer4linux/actions/workflows/ci.yml) for the latest commit. A passing headless run covers only the tested environment and scenarios.
