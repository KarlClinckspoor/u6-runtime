# u6-runtime

The shared runtime of the native ports of the Ultima VI engine's games: Ultima VI
(`u6-decompiled`), and later The Savage Empire (`u6se-decompiled`) and Martian Dreams
(`u6md-decompiled`). Each game's repository adds this one as a submodule (`runtime/`) and
links it with the game's own decompiled C, which still rebuilds the original DOS programs byte
for byte.

The plan behind it is `u6-decompiled/docs/PORTING_SE_MD.md`, section 4: one runtime instead of
one fork per game, as Origin did with the engine itself.

## What is here

| Folder | What |
|---|---|
| `include/` | `compat.h`, force-included into every game source compiled for the host (far pointers on the DOS arena, Borland's library names, packed structs), and stand-ins for Borland's `dos.h`, `io.h`, `process.h`, `alloc.h`. `compat.h` includes the game's own `gamecompat.h`. `rtgame.h`: what the runtime asks of the game. |
| `sys/` | The DOS memory arena (`dosmem`), the DOS file system over the host's (`dosfs`), the backup of the saved game (`savekeep`), Borland's `rand` and `stricmp` (`borland.c`), the parsing and recording of the port-only fixes (`rtfixes`). |
| `ui/` | The settings file and the settings screen drawn over the game (F11). |
| `platform/` | The platform layer (`plat.h`), its SDL2 backend, the PC speaker as samples (`speaker.c`), host file helpers. |
| `third_party/` | Nuked OPL3, the AdLib emulator. |
| `tools/argorder.py` | finds the calls and operators whose result depends on an order C leaves open (two random draws as arguments, say), in the port that uses the runtime: `python3 runtime/tools/argorder.py`. Its list of harmless ones is `tests/argorder.txt`, here and in the game. Needs clang and CMake, no game data. |
| `tests/` | `tests/run.sh [GAME ...]`: the settings screen and its file, with 32 flags of the longest names and with each given game's own table; the player's files (saved games, copies, a full disk); the backup of the saved game, stopped at every step of a save; `wou/`'s pace settings; the window's size, where SDL2 is installed. No game data needed. |
| `docs/` | [CODE_REVIEW.md](docs/CODE_REVIEW.md): the review of this code, what it fixed and what is open. |
| `wou/` | The Worlds of Ultima layer, for The Savage Empire and Martian Dreams only (both link the same library and STRAX.DRV): the OSI rewrites (`osi.c`, `kbd.c`, `mouse.c`, `rand.c`, `timer.c`), the DOS calls and the exec handler (`dosint.c`), STRAX.DRV's AdLib entry (`strax.c`), the library's EMS, PIT, file, far pointer and LZW routines, and `--video` (`video.c`). Moved from Savage Empire's `port/sys` and `port/lib`; DGROUP offsets in their comments are Savage Empire's. Ultima VI's port has its own versions and does not compile these. |

## What each game provides

- `const RtGame rt_game` (`include/rtgame.h`): its names and the texts the runtime shows. A row it
  gives no text for (the Version, the Hero's journey, Open in Cartographer, Game speed, Idle at
  normal pace, Wake on key, Map animation limit) is not shown, nor written to its settings file. The
  last four only set `settings.game_speed`, `idle_normal`, `wake_on_key` and `map_limit`: the game's
  clock has to obey them, from its `session_apply_settings`. `wou/` has the means for two of them:
  `osi_set_map_limit`, and `osi_set_game_speed` with `OSI_gameDelay` (`wou/osi.h`).
- For the backup of the saved game (`sys/savekeep.h`): `rt_game.save_size` and `save_mark`; a call of
  `savekeep_open` once the home folder is known, for the player's own game and not for a replay; of
  `overlay_show_backup` before the game starts; `session_previous_save`;
  and `savekeep_forget` in its New game.
- For the player's own keys (`ui/keymap.h`): `rt_game.commands`, the game's commands with the key codes its own code
  looks for; `command_wait`, which says when it waits for one; and `command_aimed`, which says whose target it asks
  for, so that the command's new key confirms it. A game with its own `KBD_GetKey` calls
  `keymap_apply` there.
- The fixes' table `rt_flags`, `rt_fix_count`, `rt_flag_count` (`sys/rtfixes.h`).
- `gamecompat.h` in its include directory: its own declarations for compat.h (drivers' entries).
- The session functions the settings screen calls (`ui/overlay.h`).
- For `wou/`: its graphics driver's `mcga.h` and `vgadac.h` on the include path (the mouse calls the
  driver's entries `GRDRV_0C`, `GRDRV_0F`, `GRDRV_30`), the replay hooks `rp_value`, `rp_key`,
  `rp_mouse` with Savage Empire's numbers (`RV_MOUSE_RESET` 12, `RV_MOUSE_NBTN` 13), and the
  game's `SoundFlag`. Environment variables are the game's name in capitals plus a suffix
  (`wou_getenv`: `SE_FFMPEG`, `MD_FFMPEG`).

## Building

From the game's `CMakeLists.txt`, after finding SDL2:

    include(${CMAKE_CURRENT_SOURCE_DIR}/../runtime/runtime.cmake)
    add_executable(game ... $<TARGET_OBJECTS:rt>)

A Worlds of Ultima game adds `${RT_WOU_C}` to its executable's sources and `${RT_WOU_DIR}` to its
include path.

## The rule

A change here reaches a game only when that game moves its submodule pointer, and that game's
goldens (its sessions replayed against DOS's recorded digests) decide whether the move is
accepted. A change must keep every game's goldens identical.

## Not here yet

Still in the games' ports: the session and
recording glue (`session.c`), the OSI rewrites, the timer, keyboard and mouse, the graphics and
music drivers, the generators (`gen_bss.py`, `gen_block.py`, `gen_dgroup.py`) and the proof
tools (`rp.py`, `u6golden.py`, `segslots.py`).
