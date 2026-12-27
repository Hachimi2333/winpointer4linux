#!/bin/bash
set -eu
cd "$(dirname "$0")/.."
lib=$(realpath "${1:-build/libwinpointer4linux-gnome.so}")
dir=$(mktemp -d)
trap 'rm -rf "$dir"' EXIT
unset XDG_SESSION_ID DISPLAY WAYLAND_DISPLAY DBUS_SESSION_BUS_ADDRESS DBUS_STARTER_ADDRESS LD_PRELOAD
export HOME="$dir" XDG_RUNTIME_DIR="$dir" XDG_CONFIG_HOME="$dir/.config" XDG_CACHE_HOME="$dir/.cache" XDG_DATA_HOME="$dir/.local/share"
export GSETTINGS_BACKEND=memory GIO_USE_VFS=local NO_AT_BRIDGE=1 LIBGL_ALWAYS_SOFTWARE=1
timeout -k 3 45 dbus-run-session --dbus-daemon="$(command -v dbus-daemon)" --config-file="$PWD/tests/session.conf" -- bash -eu -c '
	preload="$PWD/build/libheadless-fixture.so"
	if [ -z "${WPL_BASELINE:-}" ]; then
		preload="$1:$preload"
		ready="WinPointer4Linux: ready (2 displays"
		replay="WPL replay passed"
	else
		ready="Added virtual monitor Meta-1"
		replay="WPL baseline position ready"
	fi
	WPL_HEADLESS_TEST=1 WINPOINTER4LINUX_SESSION=1 LD_PRELOAD="$preload" gnome-shell --headless --wayland --virtual-monitor 1920x1080 --virtual-monitor 2560x1440 >"$HOME/shell.log" 2>&1 &
	shell=$!
	trap "kill $shell 2>/dev/null || true; wait $shell || true; cat $HOME/shell.log" EXIT
	shell_ready() {
		grep -q "GNOME Shell started" "$HOME/shell.log" && grep -q "$ready" "$HOME/shell.log"
	}
	for i in {1..50}; do
		kill -0 "$shell"
		if shell_ready; then break; fi
		sleep .2
	done
	shell_ready
	marker=""
	if [ -n "${WPL_DELAYED_LAYOUT:-}" ] && [ -z "${WPL_BASELINE:-}" ]; then
		marker="$XDG_CONFIG_HOME/winpointer4linux/startup-pending"
		mkdir -p "$(dirname "$marker")"
		touch "$marker" "$HOME/begin-change"
		for i in {1..20}; do
			if grep -q "WPL monitor change started" "$HOME/shell.log"; then break; fi
			sleep .1
		done
		grep -q "WPL monitor change started" "$HOME/shell.log"
		sleep 12
		test -e "$marker" || { echo "Guard cleared before layout recovery" >&2; exit 1; }
	fi
	gdbus call --session --dest org.gnome.Mutter.DisplayConfig --object-path /org/gnome/Mutter/DisplayConfig --method org.gnome.Mutter.DisplayConfig.GetCurrentState
	"$PWD/tests/mixed.sh"
	touch "$HOME/start-replay"
	for i in {1..100}; do
		kill -0 "$shell"
		if [ "$(grep -c "$replay" "$HOME/shell.log")" = 2 ]; then break; fi
		sleep .1
	done
	test "$(grep -c "$replay" "$HOME/shell.log")" = 2 || {
		echo "Expected exactly one input-thread replay per display" >&2
		exit 1
	}
	sleep 1
	"$PWD/tests/relative.sh"
	if [ -n "$marker" ]; then
		for i in {1..50}; do
			test -e "$marker" || break
			sleep .1
		done
		test ! -e "$marker" || { echo "Guard still set after layout recovery" >&2; exit 1; }
	fi
	kill -0 "$shell"
' -- "$lib"
