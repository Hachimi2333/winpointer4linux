#!/bin/bash
# Smoke-test the installed adapter, without mock objects, in a private graphical session.
set -euo pipefail
cd "$(dirname "$0")/.."
dir=$(mktemp -d)
trap 'rm -rf "$dir"' EXIT
unset XDG_SESSION_ID DISPLAY WAYLAND_DISPLAY LD_PRELOAD XAUTHORITY
export HOME="$dir" XDG_CONFIG_HOME="$dir/.config" XDG_CACHE_HOME="$dir/.cache" XDG_DATA_HOME="$dir/.local/share"
export GSETTINGS_BACKEND=memory GIO_USE_VFS=local NO_AT_BRIDGE=1 LIBGL_ALWAYS_SOFTWARE=1
mkdir -p "$HOME/Desktop"
cmake --install build --prefix "$HOME/.local"
unset LD_LIBRARY_PATH
"$HOME/.local/bin/winpointer4linux" enable
unset DBUS_SESSION_BUS_ADDRESS
export XDG_RUNTIME_DIR="$dir"
timeout -k 3 28 dbus-run-session --dbus-daemon="$(command -v dbus-daemon)" --config-file="$PWD/tests/session.conf" -- bash -eu -c '
    marker="$XDG_CONFIG_HOME/winpointer4linux/startup-pending"
    "$HOME/.local/bin/winpointer4linux" --preflight
    test -f "$marker"
    LD_BIND_NOW=1 LD_DEBUG=bindings LD_DEBUG_OUTPUT="$HOME/bind" WINPOINTER4LINUX_SESSION=1 LD_PRELOAD="$HOME/.local/lib/winpointer4linux/libwinpointer4linux-gnome.so" gnome-shell --mode=ubuntu --headless --wayland --no-x11 --virtual-monitor 2560x1440 >"$HOME/shell.log" 2>&1 &
    shell=$!
    trap "kill $shell 2>/dev/null || true; wait $shell || true; grep -E \"WinPointer4Linux|GNOME.Shell.started|Shutting.down\" $HOME/shell.log || true" EXIT
    for i in {1..85}; do
        kill -0 "$shell"
        test -e "$marker" || break
        sleep .2
    done
    test ! -e "$marker"
    grep -q "WinPointer4Linux: ready (1 displays" "$HOME/shell.log"
    for symbol in pointer_get_dx pointer_get_dy destroy; do
        grep "binding file .*libmutter-51.* to .*libwinpointer4linux-gnome.*libinput_event_$symbol" "$HOME/bind.$shell" | head -1 | grep .
    done
    for symbol in dx dy; do
        grep "binding file .*libmutter-51.* to .*libinput.so.*libinput_event_pointer_get_${symbol}_unaccelerated" "$HOME/bind.$shell" | head -1 | grep .
    done
    kill -0 "$shell"
'
