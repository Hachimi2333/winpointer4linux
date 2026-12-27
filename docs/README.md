# WinPointer4Linux documentation

WinPointer4Linux changes desktop pointer motion for selected external mice in the current user's Ubuntu Wayland session. Start with the [installation and configuration guide](../README.md) or review the [system changes](system-changes.md) before installing.

| Question | Guide |
| --- | --- |
| Which files change, what survives uninstall and how can I check? | [System changes and file inventory](system-changes.md) |
| Why did motion change after an upgrade? How do I recover if login fails? | [Troubleshooting and recovery](troubleshooting.md) |
| Why does the adapter run inside GNOME Shell? How does it handle mixed scaling? | [Architecture and pointer motion](architecture.md) |
| How do I test a change or assess a GNOME upgrade? | [Verification guide](verification.md) |
| What was tested locally and what still needs a physical mouse? | [Historical validation](verification.md#historical-validation) and [real desktop checks](verification.md#checks-on-a-real-desktop) |
| How do I report a bug or open a pull request? | [Contributing](../CONTRIBUTING.md) |
| What instructions apply to coding agents? | [Agent guide](../AGENTS.md) |

## Installed, configured and loaded

These states can differ during an update or after disabling the adapter.

- **Installed** means the program files exist under `~/.local`. A plain `cmake --install` only copies files.
- **Configured** means the Ubuntu Shell service has the expected per-user override. Successful runs of `./install.sh install` and `./install.sh update` already call `enable`.
- **Loaded** means the current Shell process has mapped the library. It may still be running an earlier copy after an update. Disabling the next launch also leaves the running copy in memory.

After a normal logout and login, run `~/.local/bin/winpointer4linux status` to check the last two states. Use `~/.local/bin/winpointer4linux devices` to check which mice qualify.

[Example configuration](../config.example.ini) · [English README](../README.md) · [Chinese README](../README.zh-CN.md)
