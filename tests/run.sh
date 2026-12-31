#!/bin/sh
# tests/run.sh [GAME_REPOSITORY ...]: the runtime's own tests, which need no game, and only the last of them SDL.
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
		-o "$tmp/$name" "$here/settings_test.c" "$rt/ui/settings.c" "$rt/ui/keymap.c" "$rt/sys/rtfixes.c" "$rt/platform/hostfs.c" "$@"
	mkdir "$tmp/$name.home"
	"$tmp/$name" "$tmp/$name.home" ${PPM:+"$PPM-$name.ppm"} 2>"$tmp/$name.err" || { tail -n 5 "$tmp/$name.err"; exit 1; }
}
build longest-names
build pace -DPACE	# a game with the game speed slider and the two rows beside it
for g in "$@"; do
	g=$(cd "$g" && pwd)
	build "$(basename "$g")" -DGAME_FIXES -I"$rt/sys" -I"$rt" "$g/port/sys/fixes.c"
done
# the player's files (files_test.c): the DOS file system and the copies of saved games
${CC:-cc} -std=gnu11 -g -Wall -Wextra -Wno-format-truncation -fsigned-char -fwrapv -fsanitize=address,undefined -fno-sanitize-recover=all \
	-o "$tmp/files" "$here/files_test.c" "$rt/sys/dosfs.c" "$rt/platform/hostfs.c"
mkdir "$tmp/files.home"
TMPDIR="$tmp" "$tmp/files" "$tmp/files.home"
# the backup of the saved game, stopped at every step (savekeep_test.c)
${CC:-cc} -std=gnu11 -g -Wall -Wextra -Wno-format-truncation -fsigned-char -fwrapv -fsanitize=address,undefined -fno-sanitize-recover=all \
	-o "$tmp/savekeep" "$here/savekeep_test.c" "$rt/sys/dosfs.c" "$rt/platform/hostfs.c"
mkdir "$tmp/savekeep.home"
"$tmp/savekeep" "$tmp/savekeep.home"
# the Worlds of Ultima layer's pace settings (pace_test.c)
${CC:-cc} -std=gnu11 -g -Wall -Wextra -fsigned-char -fwrapv -fsanitize=address,undefined -fno-sanitize-recover=all -I"$rt/wou" -I"$rt/platform" -I"$rt/include" \
	-o "$tmp/pace_test" "$here/pace_test.c" "$rt/wou/kbd.c" "$rt/wou/timer.c" "$rt/wou/pit.c" "$rt/ui/keymap.c"
"$tmp/pace_test"
# the window (window_test.c), without showing one; WINDOW_DRIVER=x11 on a virtual display tries a real one
if pkg-config --exists sdl2 2>/dev/null; then
	${CC:-cc} -std=gnu11 -g -Wall -Wextra -fsigned-char -fwrapv -o "$tmp/window" "$here/window_test.c" "$rt/platform/speaker.c" \
		$(pkg-config --cflags --libs sdl2)
	SDL_VIDEODRIVER=${WINDOW_DRIVER:-dummy} "$tmp/window"
else
	echo "window_test: not run (no SDL2)"
fi
# the check for an order C leaves open (tools/argorder.py), on lines it must report and lines it must not
if command -v clang > /dev/null && command -v cmake > /dev/null && command -v python3 > /dev/null; then
	python3 "$rt/tools/argorder.py" --port "$here/argorder" --list "$rt/tests/argorder.txt" > "$tmp/argorder" || :
	sed -n 's/^runtime\/tests\/argorder\/a\.c:\([0-9]*\): .*/\1/p' "$tmp/argorder" | sort -n > "$tmp/found"
	grep -n BAD "$here/argorder/a.c" | sed '1d;s/:.*//' > "$tmp/wanted"
	diff "$tmp/wanted" "$tmp/found" && echo "argorder: ok"
fi
