# Troubleshooting and recovery

If the graphical session cannot start, go directly to [recovering from a failed login](#recovering-from-a-failed-login). Otherwise, keep your current session running while investigating. Restarting GNOME Shell inside a Wayland session can end that session.

## Check the current state

Run these as the desktop user. They leave the managed files unchanged.

```bash
~/.local/bin/winpointer4linux status
~/.local/bin/winpointer4linux config
~/.local/bin/winpointer4linux devices
journalctl --user -b -u org.gnome.Shell@ubuntu.service -g WinPointer4Linux
```

| Observation | What to check next |
| --- | --- |
| `Ubuntu login: configured` and `Running Shell: not detected` | After a new installation, save your work and log out and back in. If you already did that, inspect the startup marker, runtime messages and journal. The CLI also needs access to the user manager and Shell process map. |
| `Running Shell: library loaded` after updating or disabling | The old library can remain mapped until logout. A loaded library alone does not establish which mouse is being processed. |
| `Startup pending or failed` | Give the Shell about 10 seconds after initialization. A changing layout can extend that interval. If the warning persists, inspect the journal and perform the compatibility check below. Leave the marker in place until the cause is understood. |
| `Runtime changed`, `Runtime unavailable` or an outdated record | Check the named package or file. Finish any package upgrade before testing again. |
| A mouse is listed as `Native` | Compare its bus, ID and name with the [filter rules](../README.md#configuration). An inclusion can override a name filter, while exclusions, unsupported buses and device classes still take precedence. |
| `speed must be an integer from 1 to 20` | In `config.ini`, use a value such as `speed=10`. The CLI shows `10/20` for display only. Remove trailing text and run `config` again. |

For one combined report use `~/.local/bin/winpointer4linux doctor`. It includes local file paths, device names, IDs and runtime fingerprints. Review them before sharing logs.

## After an Ubuntu or GNOME update

Check the installed copy first. This uses a virtual display and a private session bus. It leaves the saved runtime and login settings unchanged.

```bash
~/.local/bin/winpointer4linux check
```

If the check succeeds and you want the adapter enabled, run the following command. It repeats the probe on the installed library, reloads the user manager and refreshes the validation record.

```bash
~/.local/bin/winpointer4linux enable
```

Log out and back in normally. If the check fails, keep native motion while diagnosing the failure. A new major version, a changed service command or an incompatible binding requires review. Avoid editing `tested-runtime` or running `--preflight` manually. The latter creates the very marker that can block the next login.

## Recovering from a failed login

1. Try signing in again. An interrupted adapter startup can leave `startup-pending`, causing the next Shell launch to skip the adapter.
2. If necessary, switch to a text console with Ctrl+Alt+F3 and sign in as the affected user. Run `~/.local/bin/winpointer4linux disable`. This removes the managed login override and state files while keeping the installed program and user settings.
3. If the CLI is missing or refuses a modified drop-in, inspect the exact file below. Use the same `XDG_CONFIG_HOME` as the graphical session if you customized it.

```bash
base="${XDG_CONFIG_HOME:-$HOME/.config}"
unit="$base/systemd/user/org.gnome.Shell@ubuntu.service.d/90-winpointer4linux.conf"
cat -- "$unit"
```

If you confirm that this is the WinPointer4Linux override and want to disable it, move it aside and reload the user manager. The backup no longer ends in `.conf`. Preserve any existing backup when prompted.

```bash
mv -i -- "$unit" "$unit.disabled" && systemctl --user daemon-reload
```

This manual step only moves the override. It leaves the validation record, marker, binaries and configuration on disk. Keep the backup for review. Leave the vendor service and every other drop-in untouched. After a successful reload, return to the login screen and sign in normally.

## Installation or removal stopped partway

- **Git refused the update.** Inspect `git status --short --branch` and resolve the divergence before retrying. `./install.sh install` builds the current checkout without pulling the main repository.
- **Activation failed.** The installer attempts to restore replaced program files. Review the error and the [file inventory](system-changes.md). A newly created configuration can remain. A failed reload during first activation causes the CLI to remove its newly written override.
- **The user manager was unreachable.** Run from the affected user's regular session, without `sudo`. Check `systemctl --user show org.gnome.Shell@ubuntu.service --property=DropInPaths`. A failed disable or uninstall can already have removed the files on disk. Retry the intended command after access to the user manager is restored.
- **The checkout was deleted.** If the installed CLI remains, `~/.local/bin/winpointer4linux uninstall` works without source files. Afterwards use the [read-only audit](system-changes.md#audit-the-files-before-or-after-removal) to check what remains.
