#!/bin/bash
# Called by the CLI only for check/enable. Never start a second Shell during login.
set -euo pipefail
lib=$(realpath -e -- "$1")
if [[ $lib == *[[:space:]:]* ]]; then
	echo "Unsupported preload path: $lib" >&2
	exit 1
fi
unset DISPLAY WAYLAND_DISPLAY XAUTHORITY XDG_SESSION_ID LD_PRELOAD LD_LIBRARY_PATH
unset DBUS_SESSION_BUS_ADDRESS DBUS_STARTER_ADDRESS WINPOINTER4LINUX_SESSION
export LC_ALL=C.UTF-8
dir=$(mktemp -d)
trap 'rm -r -- "$dir"' EXIT
export HOME="$dir" XDG_RUNTIME_DIR="$dir" XDG_CONFIG_HOME="$dir/.config"
export XDG_CACHE_HOME="$dir/.cache" XDG_DATA_HOME="$dir/.local/share"
export GSETTINGS_BACKEND=memory GIO_USE_VFS=local NO_AT_BRIDGE=1 LIBGL_ALWAYS_SOFTWARE=1
mkdir -p "$HOME/Desktop"

version=$(/usr/bin/gnome-shell --version)
if [[ ! $version =~ ^GNOME\ Shell\ 51\.[0-9]+([.][0-9]+)*$ ]]; then
	echo "Unsupported Shell executable: $version (expected GNOME Shell 51.x)" >&2
	exit 1
fi

# No service activation directories or connections to the user's session bus.
cat > "$dir/bus.conf" <<'BUS'
<busconfig>
	<type>session</type>
	<listen>unix:tmpdir=/tmp</listen>
	<policy context="default">
		<allow send_destination="*" eavesdrop="true"/>
		<allow eavesdrop="true"/>
		<allow own="*"/>
	</policy>
</busconfig>
BUS

timeout -k 3 25 dbus-run-session --dbus-daemon=/usr/bin/dbus-daemon \
	--config-file="$dir/bus.conf" -- /bin/bash -eu -s -- "$lib" <<'PROBE'
log="$HOME/shell.log"
LD_BIND_NOW=1 LD_DEBUG=bindings LD_DEBUG_OUTPUT="$HOME/bind" \
	WINPOINTER4LINUX_SESSION=1 LD_PRELOAD="$1" \
	/usr/bin/gnome-shell --mode=ubuntu --headless --wayland --no-x11 \
	--virtual-monitor 2560x1440 >"$log" 2>&1 &
shell=$!
cleanup() {
	result=$?
	kill "$shell" 2>/dev/null || true
	wait "$shell" || true
	if ((result != 0)); then
		tail -n 25 "$log" >&2
	fi
}
trap cleanup EXIT
for i in {1..80}; do
	kill -0 "$shell"
	if grep -q 'WinPointer4Linux: ready (1 displays' "$log" &&
		grep -q 'GNOME Shell started' "$log"; then
		break
	fi
	sleep .2
done
grep -q 'WinPointer4Linux: ready (1 displays' "$log"
grep -q 'GNOME Shell started' "$log"

# Check the actual provider of each symbol, including the two unaccelerated paths.
# The trailing delimiter prevents a dx_unaccelerated binding from satisfying dx.
binding() {
	local target=$1 symbol=$2
	local source='binding file .*/libmutter-51[.]so[.]0 .* to .*/'
	if ! grep -Eq "$source$target .* symbol .$symbol[^[:alnum:]_]" "$HOME/bind.$shell"; then
		echo "Unexpected or missing Mutter binding: $symbol -> $target" >&2
		exit 1
	fi
}
for suffix in pointer_get_dx pointer_get_dy destroy; do
	binding 'libwinpointer4linux-gnome[.]so' "libinput_event_$suffix"
done
for axis in dx dy; do
	binding 'libinput[.]so[.]10' "libinput_event_pointer_get_${axis}_unaccelerated"
done
kill -0 "$shell"
echo "Isolated GNOME Shell initialized. Five libinput bindings verified." >&2
echo GNOME-51-OK
PROBE
