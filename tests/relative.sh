#!/bin/bash
set -eu
# Only trust the display names emitted by this test's isolated headless compositor.
test "$XDG_RUNTIME_DIR" = "$HOME"
grep -q "Added virtual monitor Meta-1" "$HOME/shell.log"
base="$HOME/relative"
test -s "$base.wayland"
export WAYLAND_DISPLAY=$(cat "$base.wayland")
test -S "$XDG_RUNTIME_DIR/$WAYLAND_DISPLAY"
SDL_VIDEO_DRIVER=wayland build/relative-test
serial=$(gdbus call --session --dest org.gnome.Mutter.DisplayConfig --object-path /org/gnome/Mutter/DisplayConfig --method org.gnome.Mutter.DisplayConfig.GetCurrentState | cut -d" " -f2 | tr -d ,)
gdbus call --session --dest org.gnome.Mutter.DisplayConfig --object-path /org/gnome/Mutter/DisplayConfig --method org.gnome.Mutter.DisplayConfig.ApplyMonitorsConfig "$serial" 1 "[(0,0,1.0,0,true,[('Meta-1','2560x1440@60.000',{})])]" "{}"
sleep 1
if test -s "$base.x11"; then
    export DISPLAY=$(cat "$base.x11")
    export XAUTHORITY=$(cat "$base.xauth")
    test "${XAUTHORITY#"$XDG_RUNTIME_DIR/"}" != "$XAUTHORITY"
    xdpyinfo >/dev/null
    sleep .5
    SDL_VIDEO_DRIVER=x11 build/relative-test
else
    echo "No isolated XWayland display" >&2
    exit 1
fi
