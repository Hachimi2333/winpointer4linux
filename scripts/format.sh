#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."

case "$#:${1-}" in
	0:) flags=(-i) ;;
	1:--check) flags=(--dry-run --Werror) ;;
	*) echo "Usage: $0 [--check]" >&2; exit 2 ;;
esac

shopt -s globstar nullglob
files=({src,tests}/**/*.{cpp,hpp})
exec clang-format --style=file "${flags[@]}" "${files[@]}"
