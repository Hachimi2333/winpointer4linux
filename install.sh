#!/usr/bin/env bash
# Manage the per-user installation from a checkout, never the running Shell.
set -euo pipefail

usage() {
	cat <<'HELP'
Usage: ./install.sh {install|update|uninstall}
  install     Build, check and enable the current checkout under ~/.local
  update      Fast-forward the current branch, then install and enable it
  uninstall   Disable and remove the installed program, keeping config.ini
Run as your desktop user. Changes take effect on the next Ubuntu login.
HELP
}

die() {
	echo "WinPointer4Linux: $*" >&2
	exit 1
}

[[ $# == 1 ]] || { usage >&2; exit 2; }
case "$1" in
	-h|--help) usage; exit 0 ;;
	install|update|uninstall) ;;
	*) usage >&2; exit 2 ;;
esac

(( EUID != 0 )) || die "Run as your desktop user without sudo."
[[ ${HOME:-} == /* ]] || die "HOME must be an absolute path."
prefix="$HOME/.local"
app="$prefix/bin/winpointer4linux"
if [[ $1 == uninstall ]]; then
	[[ -x $app ]] || die "No installed executable at $app"
	exec "$app" uninstall
fi

cd -- "$(dirname -- "${BASH_SOURCE[0]}")"
if [[ -e .git ]]; then
	command -v git >/dev/null || die "Git is required to update this checkout and its submodules."
fi
if [[ $1 == update ]]; then
	[[ -e .git ]] || die "Update requires a Git checkout. Use install for local sources."
	git pull --ff-only
	# The pull may have changed this script as well as the application.
	exec ./install.sh install
fi

for tool in cmake ninja pkg-config dbus-run-session systemctl; do
	command -v "$tool" >/dev/null || die "Missing $tool. See the prerequisites in README.md."
done
if [[ -e .git ]]; then
	git submodule update --init --recursive
fi
[[ -f third_party/windows-pointer-linux/CMakeLists.txt ]] ||
	die "Missing pointer engine. Clone the repository with --recurse-submodules."

# Keep the user's development build and its test options intact.
build_dir=build/install
cmake -S . -B "$build_dir" -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DBUILD_TESTING=OFF
cmake --build "$build_dir"

mkdir -p -- "$prefix"
work=$(mktemp -d "$prefix/.winpointer4linux.XXXXXXXX")
stage="$work/.local"
replaced=()
cleanup() {
	local result=$? path
	if (( result != 0 && ${#replaced[@]} )); then
		echo "Installation failed. Restoring previous files from $work/old" >&2
		for path in "${replaced[@]}"; do
			if [[ -f $work/old/$path ]]; then
				mv -fT -- "$work/old/$path" "$prefix/$path"
			else
				rm -f -- "$prefix/$path"
			fi
		done
	fi
	rm -rf -- "$work"
}
trap cleanup EXIT
trap 'exit 1' HUP INT TERM

unset DESTDIR
cmake --install "$build_dir" --prefix "$stage"
# Validate the real user configuration, then probe the staged library in isolation.
"$stage/bin/winpointer4linux" config
HOME="$work" "$stage/bin/winpointer4linux" check

config="${XDG_CONFIG_HOME:-$HOME/.config}/winpointer4linux/config.ini"
if [[ ! -e $config && ! -L $config ]]; then
	install -Dm600 -- config.example.ini "$config"
fi

# Rename each file into place so a live Shell keeps its original mapping.
# Hard links preserve the inodes recorded by the previous compatibility check.
mkdir -p -- "$prefix"/{bin,lib/winpointer4linux} "$work/old"/{bin,lib/winpointer4linux}
for file in "$stage"/lib/winpointer4linux/* "$stage/bin/winpointer4linux"; do
	path=${file#"$stage"/}
	target="$prefix/$path"
	if [[ -e $target || -L $target ]]; then
		[[ -f $target && ! -L $target ]] || die "Refusing to replace $target"
		ln -- "$target" "$work/old/$path"
	fi
	mv -fT -- "$file" "$target"
	replaced+=("$path")
done
"$app" enable
