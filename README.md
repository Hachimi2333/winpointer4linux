# WinPointer4Linux

English | [简体中文](README.zh-CN.md)

A per-user GNOME 51 Wayland adapter that applies the Windows 11 pointer motion engine from [windows-pointer-linux](https://github.com/junaga/windows-pointer-linux) to external physical mice on Ubuntu.

By default, pointer speed is `10/20`, Enhance Pointer Precision (EPP) is enabled, and the effective DPI is derived from the GNOME scale of the monitor where the pointer sits (`round(96 × scale)`).

> [!WARNING]
> This project targets **Ubuntu 26.10 x86-64** running `org.gnome.Shell@ubuntu.service` (**GNOME Shell / Mutter 51.0**, Wayland, `libinput 1.31.3`). The adapter relies on GNOME 51 internal ABIs and runtime symbol resolution. It leaves system Mutter and libinput untouched. Do **not** add it to a global `LD_PRELOAD`, and do **not** restart GNOME Shell inside an active Wayland session.

## Features

- **Upstream Windows 11 motion engine:** Integrates the pinned `windows-pointer-linux` submodule (`0bdd644d420737a7aea506e252fc5e12db34c599`) with the Hyprland plugin and standalone tools disabled.
- **Mixed-DPI multi-monitor handling:** Computes effective DPI from the pointer's current display scale and splits only the finished physical pixel delta across monitor boundaries, feeding each raw input report into the engine once.
- **Minimal, per-user integration:** Preloads only for the user's Ubuntu GNOME Shell service via a systemd drop-in, wraps only `libinput_event_pointer_get_dx`, `libinput_event_pointer_get_dy`, and `libinput_event_destroy`, and immediately clears `LD_PRELOAD` and `WINPOINTER4LINUX_SESSION` during library initialization.
- **No background daemon or compositor patch:** Unaccelerated reads pass directly through to system libinput. No extra login session, exclusive device grab, or Mutter rebuild is required.
- **Device filtering with overrides:** Processes USB and Bluetooth mice only; skips touchpads, tablets, common virtual devices, and built-in I²C mice, with per-ID `include` and `exclude` overrides.
- **Fail-safe startup guard:** Runs a `--preflight` check before every Shell launch and falls back to native libinput motion if runtime files change, configuration is invalid, or the previous startup did not complete cleanly.

## Prerequisites

- **Build:** Git, a C++23 compiler (tested with GCC 15.3), CMake ≥ 3.25, Ninja, `pkg-config`, `libinput`, `libudev`, and GLib/GObject.
- **Compatibility check and activation:** Ubuntu amd64, GNOME Shell and Mutter 51.x, libinput.so.10, `dpkg-query`, Bash, `dbus-run-session`, and a working headless GNOME Shell.
- **Development tests (optional):** Unit tests use GoogleTest. Full input replay also requires Xwayland, SDL3 development files, `gdbus`, and `xdpyinfo`.
- **Developer checks (optional):** `clang-format`, `clang-tidy`, and `clangd`.

Install any missing dependencies on Ubuntu Desktop. The installer never installs system packages.

```bash
sudo apt update
sudo apt install --no-install-recommends git build-essential cmake ninja-build pkg-config \
    libinput-dev libudev-dev libglib2.0-dev dbus-daemon
```

## Install, Update, or Uninstall

Review the [system changes and file inventory](docs/system-changes.md) for all managed paths, the login override and a read-only audit you can run after removal.

Run these commands as your desktop user. If you already have a checkout, run `./install.sh install` in its root directory.

```bash
git clone https://github.com/Hachimi2333/winpointer4linux.git
cd winpointer4linux
./install.sh install
```

Choose one command from the project directory.

| Command | Purpose |
| --- | --- |
| `./install.sh install` | Install or reinstall the current checkout. Initializes submodules and builds in `build/install/`. |
| `./install.sh update` | Run `git pull --ff-only` on the current branch, then run the updated installer. Stops if the branch has diverged. |
| `./install.sh uninstall` | Use the installed program to disable and remove it. Keeps the configuration and checkout, with no rebuild. |

Installation and updates validate your configuration and probe GNOME compatibility in a staging directory before replacing files under `~/.local` and enabling the adapter. If activation fails, the script restores the previous program files. It creates a sample configuration only if missing. The default path is `~/.config/winpointer4linux/config.ini`, respecting `XDG_CONFIG_HOME`.

**Run the script without sudo.** Save your work, log out, and log back in to Ubuntu to apply the change. The script leaves the current desktop running. Check the result with `~/.local/bin/winpointer4linux status` after logging back in.

## Development Build and Verification

To run the development tests, install the additional test dependencies and initialize submodules in the checkout.

```bash
sudo apt install --no-install-recommends libgtest-dev libsdl3-dev xwayland libglib2.0-bin x11-utils
git submodule update --init --recursive
```

All build outputs live under `build/`. The development build uses that directory directly. The installer and sanitizer builds keep separate CMake caches in `build/install/` and `build/sanitize/`.

Configure, build, and run unit and isolated headless integration tests:

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo \
    -DCMAKE_EXPORT_COMPILE_COMMANDS=ON -DCMAKE_INSTALL_PREFIX="$HOME/.local"
cmake --build build
ctest --test-dir build --output-on-failure
build/winpointer4linux check
tests/install.sh
tests/installer.sh
tests/startup.sh
WPL_BASELINE=1 tests/headless.sh
tests/headless.sh
WPL_DELAYED_LAYOUT=1 tests/headless.sh
```

- `ctest` runs the upstream engine, pointer motion, and compatibility policy tests.
- `build/winpointer4linux check` tests the library in the build tree before installation. The installed command tests the copy under `~/.local`.
- `tests/install.sh` checks configuration parsing, enable, rollback on reload failure, preflight guards, disable, and uninstall in a temporary home. Both installation and startup tests run without reloading the desktop user's systemd manager.
- `tests/installer.sh` uses a temporary home and a local Git remote to exercise installation, fast-forward updates, failure recovery, and removal through the root script.
- `tests/startup.sh` launches an isolated Ubuntu-mode headless GNOME Shell and checks symbol bindings.
- `tests/headless.sh` replays synthetic reports across two virtual monitors with mixed scaling (`125%` and `166.67%`) and compares relative motion delivery against the baseline run (`WPL_BASELINE=1`).
- `WPL_DELAYED_LAYOUT=1` keeps a monitor change in progress during the startup check and verifies that the marker survives until the layout recovers.

### GitHub Actions

The [CI workflow](.github/workflows/ci.yml) checks formatting, Bash syntax, compilation, unit tests, clang-tidy, ASan, and UBSan on pushes, pull requests, and manual runs. A second job runs the compatibility, installation, startup, and replay tests as an unprivileged user in an Ubuntu 26.10 container. That job also runs on Mondays at 04:17 UTC to catch package changes.

Replay uses synthetic USB mouse metadata. CI needs no physical mouse or connection to your desktop. Recheck the local installation after an upgrade.

## Manual Installation of a Development Build

After verification passes, install into `~/.local`, copy the sample configuration only on a fresh setup, and enable the systemd user drop-in:

```bash
cmake --install build --prefix "$HOME/.local"
config="${XDG_CONFIG_HOME:-$HOME/.config}/winpointer4linux/config.ini"
test -e "$config" || install -Dm600 config.example.ini "$config"
~/.local/bin/winpointer4linux enable
```

`enable` must be invoked from the installed `~/.local/bin/winpointer4linux`. Changes take effect on your **next normal login**—save your work, log out, and log back in to Ubuntu. Locking and unlocking the screen does not restart GNOME Shell.

## Usage

```bash
~/.local/bin/winpointer4linux status
~/.local/bin/winpointer4linux check
~/.local/bin/winpointer4linux devices
~/.local/bin/winpointer4linux config
~/.local/bin/winpointer4linux doctor
```

| Command | Description |
| --- | --- |
| `status` | Shows whether the Ubuntu login drop-in is configured, whether the adapter is mapped into the running Shell, and any pending/mismatch warnings. |
| `check` | Tests the installed library in a temporary home with a private D-Bus session and virtual display. Exits nonzero on failure and leaves login settings, the startup marker, and the runtime record untouched. |
| `devices` | Lists detected mouse/touchpad input nodes and whether each resolves to `Windows` or `Native` under the current config. |
| `config` | Prints the active config file path, speed, EPP state, and DPI mode. |
| `doctor` | Prints configuration, loading status, package versions, runtime fingerprints, and device classifications. |
| `enable` | Validates configuration and runs the isolated compatibility check. Updates `tested-runtime` and clears any previous startup marker only after both the check and systemd reload succeed. |
| `disable` | Removes the drop-in, `tested-runtime`, and `startup-pending`, then reloads `systemd --user`. |
| `uninstall` | Runs `disable` and removes the installed binary, check script, shared library, and upstream license copy while keeping `~/.config/winpointer4linux/config.ini`. |

Useful status checks:

- `Ubuntu login: configured` means the systemd drop-in (`~/.config/systemd/user/org.gnome.Shell@ubuntu.service.d/90-winpointer4linux.conf`) is installed.
- `Running Shell: library loaded` confirms the adapter is mapped in the current GNOME Shell process.
- Check initialization messages with:

  ```bash
  journalctl --user -b -u org.gnome.Shell@ubuntu.service -g WinPointer4Linux
  ```

> [!NOTE]
> WinPointer4Linux does not read Windows registry settings, mouse hardware DPI, or polling rate. Keep the same mouse hardware profile when comparing across OSes; differences in display scaling or device reporting can still change perceived travel.

## Configuration

Copy [config.example.ini](config.example.ini) to `~/.config/winpointer4linux/config.ini`:

```ini
[pointer]
speed=10
epp=true

[devices]
# USB / Bluetooth vendor:product identifiers, lowercase, separated with semicolons.
# exclude=373b:1220;
# include=373b:10c9;
```

Configuration is validated during `enable` and before Shell startup, and loaded on the next login.

| Section | Key | Values | Default | Notes |
| --- | --- | --- | --- | --- |
| `[pointer]` | `speed` | Integer `1`–`20` | `10` | Windows pointer speed notch (`10` corresponds to 1× when EPP is off). |
| `[pointer]` | `epp` | `true` or `false` | `true` | Enables or disables Enhance Pointer Precision. |
| `[devices]` | `include` | Semicolon-separated lowercase `xxxx:xxxx` IDs | empty | Overrides name and built-in model exclusions only; applies to all devices sharing the ID. |
| `[devices]` | `exclude` | Semicolon-separated lowercase `xxxx:xxxx` IDs | empty | Forces native motion; takes precedence over `include`. |

Device classification uses `udev` properties and device names, so composite devices may occasionally be misclassified:

- Only devices with `ID_INPUT_MOUSE=1` on `usb` or `bluetooth` buses are considered. Touchpads, touchscreens, tablets, tablet pads, pointing sticks, joysticks, and `/sys/devices/virtual/input/` devices are skipped.
- Device names containing `touchpad`, `trackpad`, `keyboard`, `virtual`, `tablet`, or `trackpoint` (case-insensitive) are excluded by default.
- The ATK RS7 Air (`373b:1220`) exposes a mouse interface sharing its keyboard ID, so it defaults to the native path; override with `include=373b:1220;` if desired.

## GNOME upgrades and recovery

After an upgrade, run `~/.local/bin/winpointer4linux check`. It checks package versions, the system service command, and required libraries, then starts a private Shell to check the display layout, monitor signals, and five live libinput bindings. Run `enable` to update the record after a successful check. A new major release such as GNOME 52 needs adapter support before it can be enabled.

Legacy `tested-runtime` records require a fresh `enable` after installation. The root installer already performs this step. After a manual installation, run `enable` yourself or the next login will use native motion. The current desktop stays unchanged. Login checks the saved record without launching an extra Shell.

Before preloading the adapter, `--preflight` verifies:

1. `LD_PRELOAD` is currently unset and the library path contains no spaces, colons, tabs, or newlines.
2. `config.ini` is valid.
3. Shell, Mutter, and libinput package versions match `~/.config/winpointer4linux/tested-runtime`, as do the inode, size, mtime, and SHA-256 of the system Shell service template, Ubuntu mode configuration, Shell executable, Shell/Mutter/Clutter libraries, libinput, and adapter.
4. No stale `~/.config/winpointer4linux/startup-pending` marker exists.

When the check succeeds, `startup-pending` is created atomically. About 10 seconds after initialization, the adapter removes it if the display snapshot is valid. If the layout is unavailable, the adapter checks again every 10 seconds until it recovers. After system updates to GNOME, Mutter, or libinput, re-run the isolated tests before running `enable` again to refresh `tested-runtime`.

```bash
# Disable for the next login
~/.local/bin/winpointer4linux disable

# Re-enable after verifying compatibility with the current runtime
~/.local/bin/winpointer4linux enable

# Remove installed binaries while keeping ~/.config/winpointer4linux/config.ini
~/.local/bin/winpointer4linux uninstall
```

Because the adapter runs in-process with GNOME Shell, a crash in the adapter can terminate the session. If login fails:

1. Try logging in again—the lingering `startup-pending` marker automatically falls back to native motion.
2. Or switch to a TTY (`Ctrl+Alt+F3`), sign in as your user, and run `~/.local/bin/winpointer4linux disable`.
3. If the CLI itself is broken, follow the [failed login recovery steps](docs/troubleshooting.md#recovering-from-a-failed-login) to inspect and move aside only this project's override, then reload the user manager.

## Development Checks

Install optional tooling with `sudo apt install clang-format clang-tidy clangd`. Both `clang-tidy` and `clangd` consume `build/compile_commands.json`.

C++ uses Allman braces, four-column tabs for indentation and continuation lines, and a 100-column limit. The formatter runs `clang-format` (tested with 22) on `.cpp` and `.hpp` files under `src/` and `tests/` only. It works without a configured build directory.

```bash
./scripts/format.sh          # Format in place
./scripts/format.sh --check  # Check only and exit nonzero on differences
```

With a configured build tree, use `cmake --build build --target format` or `cmake --build build --target format-check`. Run static analysis and sanitizer checks separately.

```bash
clang-tidy -p build src/*.cpp
clangd --check=src/adapter.cpp --compile-commands-dir=build --tweaks=-ExpandDeducedType

cmake -S . -B build/sanitize -G Ninja \
    -DCMAKE_CXX_FLAGS='-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer'
cmake --build build/sanitize --target motion_test windows_pointer_engine_test
ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=halt_on_error=1 ctest --test-dir build/sanitize --output-on-failure
```

`--tweaks=-ExpandDeducedType` skips a clangd 22 refactoring self-test that cannot expand certain function pointer types while still verifying flags, syntax, and indexing.

## Documentation

- [Documentation index](docs/README.md) and [system changes](docs/system-changes.md)
- [Troubleshooting and recovery](docs/troubleshooting.md)
- [Architecture and pointer motion](docs/architecture.md) and [original design notes in Chinese](DESIGN.md)
- [Verification guide](docs/verification.md) and [repository conventions](AGENTS.md)

## License and Credits

- The pointer engine submodule [`third_party/windows-pointer-linux`](third_party/windows-pointer-linux) is by [junaga/windows-pointer-linux](https://github.com/junaga/windows-pointer-linux) and licensed under the **BSD 3-Clause License** (see [third_party/windows-pointer-linux/LICENSE](third_party/windows-pointer-linux/LICENSE); installed to `~/.local/lib/winpointer4linux/LICENSE.windows-pointer-linux`).
- No separate top-level `LICENSE` file has been added for the WinPointer4Linux adapter code yet.
