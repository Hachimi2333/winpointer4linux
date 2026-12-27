#!/bin/bash
# Exercise the public installer against a throwaway checkout and an offline user manager.
set -euo pipefail
cd "$(dirname "$0")/.."
dir=$(mktemp -d)
trap 'rm -rf -- "$dir"' EXIT
unset DBUS_SESSION_BUS_ADDRESS DBUS_STARTER_ADDRESS LD_PRELOAD
export HOME="$dir/home" XDG_CONFIG_HOME="$dir/config" XDG_RUNTIME_DIR="$dir"
export SYSTEMD_OFFLINE=1 GIT_ALLOW_PROTOCOL=file
mkdir "$HOME"

upstream="$dir/upstream"
checkout="$dir/checkout"
git init -q -b main "$upstream"
git -C "$upstream" config user.name "Installer test"
git -C "$upstream" config user.email "installer@example.invalid"
cp -R .gitignore CMakeLists.txt CMakePresets.json config.example.ini install.sh scripts src \
	"$upstream/"
git -C "$upstream" submodule add -q "$PWD/third_party/windows-pointer-linux" \
	third_party/windows-pointer-linux
git -C "$upstream" add .
git -C "$upstream" commit -qm "Initial installation"
git clone -q "$upstream" "$checkout"

# Invoke it from outside the checkout. Installation must initialize the submodule.
cd "$dir"
installer="$checkout/install.sh"
app="$HOME/.local/bin/winpointer4linux"
libdir="$HOME/.local/lib/winpointer4linux"
library="$libdir/libwinpointer4linux-gnome.so"
config="$XDG_CONFIG_HOME/winpointer4linux/config.ini"
stamp="$XDG_CONFIG_HOME/winpointer4linux/tested-runtime"
unit="$XDG_CONFIG_HOME/systemd/user/org.gnome.Shell@ubuntu.service.d/90-winpointer4linux.conf"
"$installer" --help
if "$installer" uninstall extra; then exit 1; fi
"$installer" install
grep -qx 'BUILD_TESTING:BOOL=OFF' "$checkout/build/install/CMakeCache.txt"
test ! -e "$checkout/build/CMakeCache.txt"
test -x "$app"
test -f "$unit"
cmp "$checkout/config.example.ini" "$config"
test "$(stat -c %a "$config")" = 600
printf '[pointer]\nspeed=13\nepp=false\n' > "$config"
cp "$config" expected.ini

# Update both the installer and a shipped file, and verify the new script was used.
printf '\necho updated > "$HOME/updated"\n' >> "$upstream/install.sh"
printf '\n# Test update\n' >> "$upstream/scripts/check-gnome.sh"
git -C "$upstream" commit -qam "Update installer and probe"
"$installer" update
test -f "$HOME/updated"
cmp "$upstream/scripts/check-gnome.sh" "$libdir/check-gnome.sh"
cmp expected.ini "$config"
cp "$stamp" verified
inode=$(stat -c %i "$library")

# No user bus exists in this temporary home. A failed reload must restore the old files.
if SYSTEMD_OFFLINE=0 "$installer" install; then exit 1; fi
test "$(stat -c %i "$library")" = "$inode"
cmp verified "$stamp"
"$app" --preflight

"$installer" uninstall
test ! -e "$unit"
test ! -e "$stamp"
test ! -e "$app"
test ! -e "$library"
cmp expected.ini "$config"
echo "Installer, fast-forward update, rollback and uninstall passed"
