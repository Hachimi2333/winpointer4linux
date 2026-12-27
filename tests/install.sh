#!/bin/bash
# Verify the drop-in offline. Never reload the desktop user's service manager.
set -euo pipefail
cd "$(dirname "$0")/.."
dir=$(mktemp -d)
trap 'rm -rf "$dir"' EXIT
unset DBUS_SESSION_BUS_ADDRESS DBUS_STARTER_ADDRESS LD_PRELOAD
export HOME="$dir" XDG_CONFIG_HOME="$dir/.config" XDG_RUNTIME_DIR="$dir"
export SYSTEMD_OFFLINE=1
cmake --install build --prefix "$HOME/.local"
app="$HOME/.local/bin/winpointer4linux"
libdir="$HOME/.local/lib/winpointer4linux"
library="$libdir/libwinpointer4linux-gnome.so"
probe="$libdir/check-gnome.sh"
cfg="$XDG_CONFIG_HOME/winpointer4linux"
unit="$XDG_CONFIG_HOME/systemd/user/org.gnome.Shell@ubuntu.service.d/90-winpointer4linux.conf"

expect_failure() {
	local status=0
	"$@" || status=$?
	if ((status != 1)); then
		echo "Expected exit code 1, got $status from $*" >&2
		exit 1
	fi
}

mkdir -p "$cfg"
for bad in 'speed=0' 'speed=21' 'speed=10 trailing data' 'speed=5.5' 'epp=invalid'; do
	printf '[pointer]\n%s\n' "$bad" > "$cfg/config.ini"
	expect_failure "$app" config
done
printf '[pointer]\nspeed= 20 \nepp=false\n' > "$cfg/config.ini"
"$app" config | grep -q 'Speed: 20/20, EPP: off'
rm "$cfg/config.ini"

"$app" check
test ! -e "$cfg/tested-runtime"
test ! -e "$cfg/startup-pending"
test ! -e "$unit"

# A failed first enable must not install a drop-in or authorize a runtime.
expect_failure env SYSTEMD_OFFLINE=0 "$app" enable
test ! -e "$unit"
test ! -e "$cfg/tested-runtime"

"$app" enable
test -f "$unit"
systemd-analyze --user verify org.gnome.Shell@ubuntu.service
grep -qx winpointer4linux-runtime-v2 "$cfg/tested-runtime"
cp "$cfg/tested-runtime" "$dir/verified"

# An unchanged inode, size and mtime must not hide a changed library.
cp -p "$library" "$dir/original"
printf 'X' | dd of="$library" bs=1 count=1 conv=notrunc status=none
touch -r "$dir/original" "$library"
expect_failure "$app" --preflight
test ! -e "$cfg/startup-pending"
cat "$dir/original" > "$library"
touch -r "$dir/original" "$library"

"$app" --preflight
expect_failure "$app" --preflight

# Even a successful child exit without the binding confirmation must fail closed.
mv "$probe" "$dir/real-probe"
printf 'exit 0\n' > "$probe"
expect_failure "$app" check
expect_failure "$app" enable
test -f "$cfg/startup-pending"
cmp "$cfg/tested-runtime" "$dir/verified"
mv "$dir/real-probe" "$probe"
echo changed > "$cfg/tested-runtime"

# A failed re-enable must preserve both guards and the existing drop-in.
expect_failure env SYSTEMD_OFFLINE=0 "$app" enable
test -f "$unit"
test -f "$cfg/startup-pending"
grep -qx changed "$cfg/tested-runtime"
rm "$cfg/startup-pending"
expect_failure "$app" --preflight
test ! -e "$cfg/startup-pending"
"$app" disable
test ! -e "$unit"
cp config.example.ini "$cfg/config.ini"
"$app" enable
printf '[pointer]\nspeed=10 trailing data\n' > "$cfg/config.ini"
expect_failure "$app" --preflight
test ! -e "$cfg/startup-pending"
"$app" uninstall
test ! -e "$unit"
test ! -e "$app"
test ! -e "$library"
test ! -e "$probe"
test -f "$cfg/config.ini"
echo "Install, startup guard, recovery and uninstall passed"
