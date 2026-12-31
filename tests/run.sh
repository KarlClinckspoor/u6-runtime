#!/bin/sh
# tests/run.sh [GAME_REPOSITORY ...]: the runtime's own tests, which need neither SDL nor a game.
# settings_test.c with 32 flags of the longest names, without and with the game speed's rows, then with the fixes table of each game given
# (its port/sys/fixes.c, or a game the runtime is a submodule of: tests/run.sh ..).
set -e
here=$(cd "$(dirname "$0")" && pwd)
rt=$(dirname "$here")
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
build() {	# NAME [compiler arguments]
	name=$1
	shift
	${CC:-cc} -std=gnu11 -g -Wall -Wextra -Wno-format-truncation -fsigned-char -fwrapv -fsanitize=address,undefined -fno-sanitize-recover=all \
		-o "$tmp/$name" "$here/settings_test.c" "$rt/ui/settings.c" "$rt/sys/rtfixes.c" "$@"
	mkdir "$tmp/$name.home"
	"$tmp/$name" "$tmp/$name.home" ${PPM:+"$PPM-$name.ppm"} 2>"$tmp/$name.err" || { tail -n 5 "$tmp/$name.err"; exit 1; }
}
build longest-names
build pace -DPACE	# a game with the game speed slider and the two rows beside it
for g in "$@"; do
	g=$(cd "$g" && pwd)
	build "$(basename "$g")" -DGAME_FIXES -I"$rt/sys" -I"$rt" "$g/port/sys/fixes.c"
done
