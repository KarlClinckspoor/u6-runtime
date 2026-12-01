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
| `sys/` | The DOS memory arena (`dosmem`), the DOS file system over the host's (`dosfs`), Borland's `rand` and `stricmp` (`borland.c`), the parsing and recording of the port-only fixes (`rtfixes`). |
| `ui/` | The settings file and the settings screen drawn over the game (F11). |
| `platform/` | The platform layer (`plat.h`), its SDL2 backend, host file helpers. |
| `third_party/` | Nuked OPL3, the AdLib emulator. |

## What each game provides

- `const RtGame rt_game` (`include/rtgame.h`): its names and the texts the runtime shows.
- The fixes' table `rt_flags`, `rt_fix_count`, `rt_flag_count` (`sys/rtfixes.h`).
- `gamecompat.h` in its include directory: its own declarations for compat.h (drivers' entries).
- The session functions the settings screen calls (`ui/overlay.h`).

## Building

From the game's `CMakeLists.txt`, after finding SDL2:

    include(${CMAKE_CURRENT_SOURCE_DIR}/../runtime/runtime.cmake)
    add_executable(game ... $<TARGET_OBJECTS:rt>)

## The rule

A change here reaches a game only when that game moves its submodule pointer, and that game's
goldens (its sessions replayed against DOS's recorded digests) decide whether the move is
accepted. A change must keep every game's goldens identical.

## Not here yet

Still in Ultima VI's port, to move once Savage Empire shows what is shared: the session and
recording glue (`session.c`), the OSI rewrites, the timer, keyboard and mouse, the graphics and
music drivers, the generators (`gen_bss.py`, `gen_block.py`, `gen_dgroup.py`) and the proof
tools (`rp.py`, `u6golden.py`, `segslots.py`).
