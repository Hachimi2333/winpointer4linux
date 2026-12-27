# System changes and file inventory

**Scope** — The standard installer runs as the desktop user. It installs four files under `~/.local` and adds one per-user override to `org.gnome.Shell@ubuntu.service`. It also manages a configuration file, a compatibility record and a temporary startup marker. It does not require root.

**After a successful uninstall**, the program files, service override, compatibility record and startup marker are gone. Your settings, source checkout and build outputs remain. A Shell that already loaded the library keeps its mapping until the session ends. Save your work and log out normally to finish the change.

## Files in the user's home directory

The table shows default paths for [install.sh](../install.sh). If you set `XDG_CONFIG_HOME`, replace the `~/.config` prefix in **all four** configuration paths, including the systemd path. The installed program still uses `$HOME/.local`.

| File | When it is created or changed | After `disable` | After `uninstall` |
| --- | --- | --- | --- |
| `~/.local/bin/winpointer4linux` | Installed or replaced. Runs the CLI and the login check. | Kept | Removed last |
| `~/.local/lib/winpointer4linux/libwinpointer4linux-gnome.so` | Installed or replaced. Loaded by the Ubuntu Shell on a successful preflight. | Kept | Removed |
| `~/.local/lib/winpointer4linux/check-gnome.sh` | Installed or replaced. Runs the isolated Shell probe for `check` and `enable`. | Kept | Removed |
| `~/.local/lib/winpointer4linux/LICENSE.windows-pointer-linux` | Installed or replaced with the upstream engine's license. | Kept | Removed |
| `~/.config/winpointer4linux/config.ini` | The installer creates a missing file from [config.example.ini](../config.example.ini) with mode `0600`. Existing settings are preserved. The CLI can use defaults if absent. | Kept | Kept |
| `~/.config/systemd/user/org.gnome.Shell@ubuntu.service.d/90-winpointer4linux.conf` | `enable` creates this drop-in if absent. A matching copy is reused. | Removed | Removed |
| `~/.config/winpointer4linux/tested-runtime` | `enable` writes the verified package and file identities after the probe and user manager reload succeed. | Removed | Removed |
| `~/.config/winpointer4linux/startup-pending` | Successful login preflight creates this empty file exclusively with mode `0600`. The adapter clears it after a healthy startup. Successful `enable` also clears an old marker. | Removed if present | Removed if present |

The last two columns assume the command succeeds. The CLI refuses to overwrite or remove an existing drop-in whose contents differ from its managed template. It leaves other drop-ins alone. Parent directories can remain empty after removal.

## How the login service changes

1. `enable` validates the installed command, configuration, library path and GNOME runtime. It runs a private compatibility probe before creating the override. The CLI calls `systemctl --user daemon-reload` to reread user units. It leaves the active Shell running.
2. The drop-in resets `ExecStart` for the **Ubuntu instance only**. A short shell wrapper runs the installed CLI with `--preflight`, then executes `/usr/bin/gnome-shell --mode=ubuntu`. If the CLI is missing or a check fails, the wrapper skips loading the adapter.
3. On success, the wrapper sets `LD_PRELOAD` to the installed adapter and `WINPOINTER4LINUX_SESSION=1` for that launch. The adapter clears both variables in its constructor. The program does not export them through login profiles or the user manager.
4. The adapter checks for a valid display layout about 10 seconds after initialization. If the layout is unavailable, it retries about every 10 seconds. A leftover marker blocks preloading on a later launch. Use `status` for inspection. Running `--preflight` by hand can itself create the marker.
5. `disable` removes the managed override and both state files, then reloads the user manager. `uninstall` performs that sequence before removing the four program files. If the reload fails, the state files may already be gone while the binaries remain. See [recovery](troubleshooting.md).

Preflight checks the following conditions without starting another Shell.

- `LD_PRELOAD` is unset and the library path contains no spaces, colons, tabs or newlines.
- The [runtime record](#what-the-application-reads) exists, uses the current format and matches the running system's packages and files.
- The user configuration is valid, or absent so that defaults apply.
- The CLI can create the startup marker exclusively. A marker left by a previous launch blocks this one from preloading the library.

The project adds no separate daemon, system-wide service, login session, udev rule or kernel module. It does not edit `/etc/ld.so.preload`, shell profiles, GNOME mouse preferences, hardware DPI or system libraries. The adaptation runs inside GNOME Shell, so a failure in the library can affect the entire session.

## Build files, temporary files and rollback

| Location | What happens |
| --- | --- |
| Checkout and `.git/` | `install` initializes or updates the pinned Git submodule. `update` first runs `git pull --ff-only` on the current branch and invokes the updated installer. Git may contact the configured remotes. Uninstall leaves the checkout intact. |
| `build/` in the checkout | The [CMake presets](../CMakePresets.json) put development files directly here, installer output in `build/install/` and instrumented tests in `build/sanitize/`. These caches and logs survive uninstall. |
| `~/.local/.winpointer4linux.XXXXXXXX/` | A randomly named staging directory holds a candidate installation under `.local/` and hard links to previous program files under `old/`. The installer's exit handler normally removes it. |
| A private directory from `mktemp -d` | The GNOME probe uses a temporary home, runtime, settings and cache directories, a private session bus, a virtual monitor, `bus.conf`, `shell.log` and `bind.<pid>` logs. It stops its own Shell and normally removes the directory on exit. |
| User journal | GNOME and systemd can retain diagnostic messages, such as initialization, speed, EPP and display count. Journal retention is managed by the system. Uninstall does not erase logs. |

The installer checks the candidate before replacing files. It renames each file into place so the running Shell can keep its previous mapping. If activation fails, the exit handler restores replaced files using their original inodes and removes newly installed files that had no predecessor. This rollback covers program files. It leaves any Git update, build outputs and newly created sample configuration in place. A forced termination or power loss can interrupt cleanup.

`build/install/install_manifest.txt` may list **staging paths**. The installer moves those files to the final paths in the inventory above. A manual `cmake --install` copies directly to the chosen prefix and bypasses the script's staging and rollback. The supported login setup expects `~/.local`.

The installer does not run a package manager. Dependencies you install separately remain installed. The packages, test user and system bus created by [GitHub Actions](../.github/workflows/ci.yml) are confined to its runners.

## What the application reads

- `dpkg-query` checks the installed versions and states of `gnome-shell:amd64`, `libmutter-51-0:amd64` and `libinput10:amd64`.
- The v2 runtime record contains those package entries and each checked file's path, inode, size, modification time and SHA-256 digest. This comparison detects changes since activation. It does not authenticate the files. The checked files are the adapter library plus these seven system files, which the application opens for reading.

```text
/usr/lib/systemd/user/org.gnome.Shell@.service
/usr/share/gnome-shell/modes/ubuntu.json
/usr/bin/gnome-shell
/usr/lib/gnome-shell/libshell-51.so
/usr/lib/x86_64-linux-gnu/libmutter-51.so.0
/usr/lib/x86_64-linux-gnu/mutter-51/libmutter-clutter-51.so.0
/usr/lib/x86_64-linux-gnu/libinput.so.10
```

- `status` and `doctor` query the user service's main PID and inspect `/proc/<pid>/maps` for the library. `devices` and `doctor` read udev properties such as bus, device ID and name.
- The adapter processes mouse deltas and display layout in memory. For multiple displays it queries the pointer position to select the starting display. It does not write pointer trajectories or send mouse reports to a server.
- `config`, `devices`, `status` and `doctor` leave managed files unchanged. `check` runs the temporary probe and leaves the login override, startup marker and tested runtime unchanged.

## Audit the files before or after removal

This read-only Bash snippet works even after the CLI has been uninstalled. It shows symlinks and file metadata without printing the contents of your configuration.

```bash
base="${XDG_CONFIG_HOME:-$HOME/.config}"
lib="$HOME/.local/lib/winpointer4linux"
unit="$base/systemd/user/org.gnome.Shell@ubuntu.service.d/90-winpointer4linux.conf"
for file in \
	"$HOME/.local/bin/winpointer4linux" \
	"$lib/libwinpointer4linux-gnome.so" \
	"$lib/check-gnome.sh" \
	"$lib/LICENSE.windows-pointer-linux" \
	"$base/winpointer4linux/config.ini" \
	"$base/winpointer4linux/tested-runtime" \
	"$base/winpointer4linux/startup-pending" \
	"$unit"
do
	if [[ -e $file || -L $file ]]; then
		ls -ld -- "$file"
	else
		printf 'Absent  %s\n' "$file"
	fi
done
```

In a normal user session, inspect the service definition and the drop-ins known to the user manager.

```bash
systemctl --user cat org.gnome.Shell@ubuntu.service
systemctl --user show org.gnome.Shell@ubuntu.service --property=DropInPaths
```

After a successful uninstall, only `config.ini` may remain from the eight listed paths. The system-provided service and unrelated overrides should still exist. If you also want to discard your settings, review and remove only your own `config.ini` after backing it up. Never remove the entire shared systemd configuration directory.

## Implementation references

[Installed files](../CMakeLists.txt) · [Staging and rollback](../install.sh) · [Login override and removal](../src/cli.cpp) · [Runtime inventory](../src/compatibility.cpp) · [Private probe](../scripts/check-gnome.sh) · [Adapter startup](../src/adapter.cpp)
