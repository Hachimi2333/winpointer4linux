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

- **Build:** C++23 compiler (tested with GCC 15.3), CMake ≥ 3.25, Ninja, `pkg-config`, `libinput`, `libudev`, GLib/GObject, and GoogleTest.
- **Isolated tests (optional):** GNOME Shell 51, Xwayland, SDL3 development files, `dbus-run-session`, `gdbus`, and `xdpyinfo`.
- **Developer checks (optional):** `clang-format`, `clang-tidy`, and `clangd`.

On Ubuntu:

```bash
sudo apt update
sudo apt install --no-install-recommends build-essential cmake ninja-build pkg-config \
    libgtest-dev libinput-dev libudev-dev libglib2.0-dev libsdl3-dev dbus-daemon x11-utils
```

## Build and Verify

Clone with submodules (or initialize them if already cloned):

```bash
git clone --recurse-submodules https://github.com/Hachimi2333/winpointer4linux.git
cd winpointer4linux
```

If you cloned without `--recurse-submodules`:

```bash
git submodule update --init --recursive
```

Configure, build, and run unit and isolated headless integration tests:

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo \
    -DCMAKE_EXPORT_COMPILE_COMMANDS=ON -DCMAKE_INSTALL_PREFIX="$HOME/.local"
cmake --build build
ctest --test-dir build --output-on-failure
tests/install.sh
tests/startup.sh
WPL_BASELINE=1 tests/headless.sh
tests/headless.sh
```

- `ctest` runs the upstream engine tests and this project's `motion_test` suite.
- `tests/install.sh` tests enable, preflight guards, disable, and uninstall in a temporary `HOME`.
- `tests/startup.sh` launches an isolated Ubuntu-mode headless GNOME Shell and checks symbol bindings.
- `tests/headless.sh` replays synthetic reports across two virtual monitors with mixed scaling (`125%` and `166.67%`) and compares relative motion delivery against the baseline run (`WPL_BASELINE=1`).

## Installation

After verification passes, install into `~/.local`, copy the sample configuration only on a fresh setup, and enable the systemd user drop-in:

```bash
cmake --install build --prefix "$HOME/.local"
mkdir -p ~/.config/winpointer4linux
test -e ~/.config/winpointer4linux/config.ini || install -m 600 config.example.ini ~/.config/winpointer4linux/config.ini
~/.local/bin/winpointer4linux enable
```

`enable` must be invoked from the installed `~/.local/bin/winpointer4linux`. Changes take effect on your **next normal login**—save your work, log out, and log back in to Ubuntu. Locking and unlocking the screen does not restart GNOME Shell.

## Usage

```bash
~/.local/bin/winpointer4linux status
~/.local/bin/winpointer4linux devices
~/.local/bin/winpointer4linux config
~/.local/bin/winpointer4linux doctor
```

| Command | Description |
| --- | --- |
| `status` | Shows whether the Ubuntu login drop-in is configured, whether the adapter is mapped into the running Shell, and any pending/mismatch warnings. |
| `devices` | Lists detected mouse/touchpad input nodes and whether each resolves to `Windows` or `Native` under the current config. |
| `config` | Prints the active config file path, speed, EPP state, and DPI mode. |
| `doctor` | Prints `config`, `status`, `devices`, and the current runtime library fingerprints. |
| `enable` | Validates config and runtime files, writes `tested-runtime`, installs the systemd drop-in, and reloads `systemd --user`. |
| `disable` | Removes the drop-in, `tested-runtime`, and `startup-pending`, then reloads `systemd --user`. |
| `uninstall` | Runs `disable` and removes the installed binary, shared library, and upstream license copy while keeping `~/.config/winpointer4linux/config.ini`. |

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

## Recovery and Uninstall

Before preloading the adapter, `--preflight` verifies:

1. `LD_PRELOAD` is currently unset and the library path contains no spaces, colons, tabs, or newlines.
2. `config.ini` is valid.
3. File identifiers (`inode`, size, and mtime) for `/usr/bin/gnome-shell`, `libshell-51.so`, `libmutter-51.so.0`, `libmutter-clutter-51.so.0`, `libinput.so.10`, and `libwinpointer4linux-gnome.so` match `~/.config/winpointer4linux/tested-runtime`.
4. No stale `~/.config/winpointer4linux/startup-pending` marker exists.

When the check succeeds, `startup-pending` is created atomically and removed only after GNOME Shell has stayed up for about 10 seconds with a valid display snapshot. After system updates to GNOME, Mutter, or libinput, re-run the isolated tests before running `enable` again to refresh `tested-runtime`.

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
3. If the CLI itself is broken, remove the drop-in directly and reload systemd:

   ```bash
   rm -f ~/.config/systemd/user/org.gnome.Shell@ubuntu.service.d/90-winpointer4linux.conf
   systemctl --user daemon-reload
   ```

## Development Checks

Install optional tooling with `sudo apt install clang-format clang-tidy clangd`. Both `clang-tidy` and `clangd` consume `build/compile_commands.json`.

```bash
clang-format --dry-run -Werror src/*.cpp src/*.hpp tests/*.cpp
clang-tidy -p build src/*.cpp
clangd --check=src/adapter.cpp --compile-commands-dir=build --tweaks=-ExpandDeducedType

cmake -S . -B build-sanitize -G Ninja \
    -DCMAKE_CXX_FLAGS='-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer'
cmake --build build-sanitize --target motion_test windows_pointer_engine_test
ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=halt_on_error=1 ctest --test-dir build-sanitize --output-on-failure
```

`--tweaks=-ExpandDeducedType` skips a clangd 22 refactoring self-test that cannot expand certain function pointer types while still verifying flags, syntax, and indexing.

## Documentation

- [DESIGN.md](DESIGN.md) *(in Chinese)* — pointer algorithm walkthrough, GNOME 51 integration trade-offs, test coverage, and remaining real-session validation items.

## License and Credits

- The pointer engine submodule [`third_party/windows-pointer-linux`](third_party/windows-pointer-linux) is by [junaga/windows-pointer-linux](https://github.com/junaga/windows-pointer-linux) and licensed under the **BSD 3-Clause License** (see [third_party/windows-pointer-linux/LICENSE](third_party/windows-pointer-linux/LICENSE); installed to `~/.local/lib/winpointer4linux/LICENSE.windows-pointer-linux`).
- No separate top-level `LICENSE` file has been added for the WinPointer4Linux adapter code yet.
