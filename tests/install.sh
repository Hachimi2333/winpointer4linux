#!/bin/bash
# Exercise the real management CLI in a temporary home. No login session is restarted.
set -euo pipefail
cd "$(dirname "$0")/.."
dir=$(mktemp -d)
trap 'rm -rf "$dir"' EXIT
export HOME="$dir" XDG_CONFIG_HOME="$dir/.config"
cmake --install build --prefix "$HOME/.local"
app="$HOME/.local/bin/winpointer4linux"
cfg="$XDG_CONFIG_HOME/winpointer4linux"
unit="$XDG_CONFIG_HOME/systemd/user/org.gnome.Shell@ubuntu.service.d/90-winpointer4linux.conf"
"$app" enable
test -f "$unit"
systemd-analyze --user verify org.gnome.Shell@ubuntu.service
"$app" --preflight
if "$app" --preflight; then exit 1; fi
rm "$cfg/startup-pending"
echo changed > "$cfg/tested-runtime"
if "$app" --preflight; then exit 1; fi
"$app" disable
test ! -e "$unit"
cp config.example.ini "$cfg/config.ini"
"$app" enable
echo -e '[pointer]\nspeed=99' > "$cfg/config.ini"
if "$app" --preflight; then exit 1; fi
"$app" uninstall
test ! -e "$unit"
test ! -e "$app"
test ! -e "$HOME/.local/lib/winpointer4linux/libwinpointer4linux-gnome.so"
test -f "$cfg/config.ini"
echo "Install, startup guard, recovery and uninstall passed"
