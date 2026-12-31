# Code review of the shared runtime

Reviewed on 2026-12-31, at a680007 and the two commits after it. It is the first review of this
repository by itself; the games' reviews (`docs/CODE_REVIEW.md` in each) read parts of `wou/` only
where the games' own code called for it.

## 1. What was reviewed

The code that writes the player's files first, then the rest:

- **files:** `sys/dosfs.c` (every saved game goes through it), `platform/hostfs.c` (the copies of
  saved games: recordings, `backups/`, replays), `ui/settings.c`, `ui/cartographer.c`;
- **screen and input:** `ui/overlay.c`, `platform/sdl2/plat_sdl2.c`, `platform/speaker.c`;
- **the DOS side:** `sys/dosmem.c`, `sys/borland.c`, `sys/rtfixes.c`, `include/`;
- **Worlds of Ultima:** all of `wou/`. `strax.c` is a rewrite of a driver, checked against it by the
  games' `strax_diff.py`; here it was read for memory safety and threads, not compared again.

`third_party/` was not reviewed.

Two groups of defects were looked for: **A**, the port loses or damages something of the player's, or
does something the player did not ask for; **B**, undefined behaviour and memory errors. A difference
from DOS is the games' goldens' business, not repeated here.

**How sure:** *reproduced* means that a test showed the fault before the fix and passes after it;
*read* means that it was found by reading only.

**Severity:** *critical*: a saved game can be lost. *high*: the port cannot be used, or loses settings,
in a situation a player can meet. *medium*: wrong, but rare or minor. *low*: latent or cosmetic.

## 2. Summary

| Id | Sev. | Grp | State | Where | Title |
|---|---|---|---|---|---|
| RT-001 | critical | A | fixed, reproduced | hostfs.c, `hostfs_copy_file`, `hostfs_copy_tree` | A copy that failed was reported whole: New game then removed the only saved game |
| RT-002 | critical | A | fixed, reproduced | dosfs.c, `host_copy` | A copy cut short hid the whole original for good |
| RT-003 | critical | A | fixed, reproduced | dosfs.c, `dosfs_write` | On a full disk the game was told that its save was written |
| RT-004 | high | A | fixed, reproduced | plat_sdl2.c, `plat_home_dir` | Windows: no settings and no saved games for a user whose name has an accent |
| RT-005 | high | A | fixed, reproduced | settings.c, `settings_save` | A full disk or a crash while saving emptied the settings |
| RT-006 | medium | A | fixed, reproduced | dosfs.c, `wo_save` | The same for the list of deleted files: they came back |
| RT-007 | medium | A | fixed, reproduced | hostfs.c, `hostfs_remove_tree` | Removing a folder also emptied what a link in it named |
| RT-008 | medium | A | fixed, reproduced | overlay.c, `confirm_new` | New game could start at one click, its "Sure?" left from earlier |
| RT-009 | medium | A | fixed, reproduced | plat_sdl2.c, `plat_apply_config` | Any change of a setting undid a resize by hand (B9 of the 1.2 release) |
| RT-010 | low | B | fixed, read | overlay.c, `MAX_ROWS`, `handle_key` | One row too few for 32 flags of a kind; a row that is gone could be used |
| RT-011 | low | A | fixed, read | hostfs.c, `hostfs_temp_dir` | A "fresh" folder could be one that a crashed run left |
| RT-012 | low | B | fixed, read | dosfs.c, `CANON` | A path of 32 parts at full length overran its buffer by 16 bytes |
| RT-013 | low | A | fixed, read | cartographer.c; video.c | Windows: the page's address was not UTF-8; a message named Savage Empire in every game |
| RT-020 | medium | A | fixed | dosfs.c, savekeep.c | A crash in the middle of a save leaves half of the new one and half of the old |
| RT-021 | medium | A | open: a choice | plat_sdl2.c, `ascii_of`, `scan_of` | Typed text assumes a US keyboard |
| RT-022 | low | A | open: a choice | dosfs.c, `.dosfs-deleted` | One list of deleted files, whatever the game folder |
| RT-023 | low | A | open: a choice | settings.c, `settings_save` | A line that this version does not know is dropped |
| RT-024 | low | A | open | wou/video.c | `--video` without ffmpeg ends the game without a word (Linux, Mac) |
| RT-025 | low | B | open | sys/rtfixes.c, `fixes_from_recording`, `fixes_log` | Lists of 512 bytes, where the settings have 1024 |
| RT-026 | low | B | open | wou/lzw.c | A damaged data file can write past the unpacked buffer |

## 3. Fixed

The tests named are run by `tests/run.sh`. A full disk is made there with a limit on a file's size.

**RT-001. A copy that failed was reported whole.** `hostfs_copy_file` did not look at `fwrite`'s or
`fread`'s result, only at `fclose`'s, which reports the last buffer alone. `hostfs_copy_tree` ignored a
folder that it could not make or read. All three games' New game copies the saved game to
`backups/` and removes the original only if the copy succeeded, so on a nearly full disk it could remove
the only whole one. Now every step is checked, and half a file is not left behind. (`files_test.c`)

**RT-002. A copy cut short hid the original.** The first write to a file of the game folder copies it
into the home folder, and a rename copies it too. When that copy failed, the part written stayed. The
home folder comes first in every lookup, so from then on the game read the half file. It is removed now.
(`files_test.c`)

**RT-003. A full disk was not reported to the game.** `fwrite` only fills a buffer. The error came at
`fflush`, which `dosfs_write` ignored, so DOS's sign of a full disk, a count smaller than asked, never
reached the game's own check ("disk full"). It gets a count of 0 now. The file is opened again as well: the
C library keeps the bytes it could not write and would fail every later call. (`files_test.c`)

**RT-004. Windows: names outside ASCII.** SDL gives its paths in UTF-8, while `fopen` and the `...A` calls take
the code page. For a user called João, the home folder was a path that does not exist: nothing could be
written there. Reproduced under Wine with the user folders `joão` and `李` (lǐ, a surname), code page 1252. The
paths are converted now; a name that the code page cannot hold goes by its 8.3 name. Wine again: both
work. Not tried on a real Windows.

**RT-005, RT-006. Files emptied before they were written.** The settings and the list of deleted files were
opened with `"w"`, which empties them, and then written. They now go to `NAME.new`, which takes the old
one's place in one step (`hostfs_replace`) once it is whole. (`settings_test.c`, `files_test.c`)

**RT-007. Links.** `hostfs_remove_tree` removes old recordings, replays' temporary homes and, at New game, the
saved game. It followed links to folders and removed the files in them. It removes the link alone now;
on Windows a junction too (that part was read, not run). (`files_test.c`)

**RT-008. New game's "Sure?"** Only a key other than Enter took the question back. A click on another row or
tab, or closing the screen, left it standing, and the next single click on New game started it. The saved game
goes to `backups/`, so nothing was lost. (`settings_test.c`)

**RT-009.** See `plat_apply_config`. (`window_test.c`)

**RT-010 to RT-013** are latent: no game has 32 flags of a kind, no game uses paths that deep, and a
temporary folder's name repeats only when a process number does.

## 4. Open

**RT-020. A save is not one step.** The game writes its saved game as DOS did, file by file over the old one. If the
port or the PC stops halfway, the files do not fit together. DOS had the same risk. The game still saves so, but
the port now keeps one complete save aside (`sys/savekeep.c`, 2026-12-31): the save on the disk is copied to
`backups/last-save.tar` before a new one changes it, and a file beside it says whether the save was finished.
The settings screen goes back to the copy, and offers to after a save that was not. `tests/savekeep_test.c`
stops a program at every step of a save, of the copy and of going back.

**RT-021. Keyboards other than US.** The port turns keys into the BIOS's codes itself, with a US keyboard's
shifted characters, and drops keys that a US keyboard does not have. On a Brazilian ABNT2 keyboard, for one,
the `/ ?` key gives nothing, and Shift with a digit gives the US character. Letters are right on any
layout. A command can have another key (`ui/keymap.c`), but typed text is as before: a known limit of 1.2.
SDL's text events would solve it, but they arrive apart from the key's own event and would change
what a recording holds for such a key.

**RT-022. The list of deleted files** belongs to the home folder, not to a game folder. A player who
points the port at another copy of the game keeps the list. The names in it are files of the saved game, so
the effect is the right one for the usual case.

**RT-023. Unknown settings.** An older version that saves its settings drops the lines of a newer one.
It matters only to players who go back a version.

**RT-024. `--video` without ffmpeg.** `popen` succeeds as soon as there is a shell, and the first frame written to
the finished pipe ends the process by SIGPIPE. A tool's option, not the player's path.

**RT-025. The recordings' lists.** 512 bytes hold every game's names today; `settings_test.c` fails when one
game's no longer do.

**RT-026. Damaged data files.** The decoder trusts its input, as DOS's did. In the DOS arena that is
harmless to the host; into a buffer outside it (the start programs' loads without a work area) it is not.

## 5. Limits

- Windows was tried under Wine only, macOS not at all. The Windows part of `files_test.c` (no full disk, no links) passes
  under Wine.
- Full disks were simulated by a limit on each file's size, not by a disk that is full.
- The audio thread's queues (`speaker.c`, `strax.c`) were read, not tested with a race detector.
