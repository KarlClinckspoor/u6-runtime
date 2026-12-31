/* The backup of the saved game: the last complete save, kept aside while the game writes the next.
 *
 * All three games save as Ultima VI does, file by file over the save before. While the player plays,
 * areas left behind go to SAVEGAME\OBJBLKxx.TMP, which no save counts on. The save itself deletes
 * each changed OBJBLKxx, renames its .TMP to it, and writes OBJLIST last. A crash or a power cut in
 * between leaves files of two saves.
 *
 * This watches the game's file calls (dosfs_set_watch), so the game does not know of it:
 *   - the first change to a file of SAVEGAME that is not a .TMP begins a save. The files of the save
 *     before are copied to backups/last-save.tar, which takes the older backup's place in one step
 *     and only when it is whole; then backups/last-save.state says "unfinished";
 *   - closing an OBJLIST that was written ends it. When no write failed, the state says "whole".
 * A saved game is kept only if it is whole and has a character. While the state says "unfinished"
 * nothing is copied: half a save never takes the good backup's place. A copy that fails (a full
 * disk) leaves the older backup, and never stops the game's save. */
#ifndef SAVEKEEP_H
#define SAVEKEEP_H

#include <stddef.h>

/* Starts to watch, for the player's own game: not in a replay, whose home is not theirs. HOME: the
 * folder laid over the game folder (dosfs_init). The sizes come from rt_game.save_size, save_mark;
 * without them nothing is kept. */
void savekeep_open(const char *home);
/* 1 when there is a backup; WHEN (0: not wanted): the time that save was made, "Dec 31, 14:05" */
int savekeep_time(char *when, size_t size);
/* 1 while the saved game is one whose writing did not come to its end */
int savekeep_unfinished(void);
/* 1, once, after a save of this session that could not be written whole */
int savekeep_failed_now(void);
/* The backup becomes the saved game; the one it replaces is moved to backups/SAVEGAME-DATE-TIME. 0, or
 * -1 when it could not be done, and then the saved game is as it was. The game must not go on with
 * what it has in memory: the port starts again. */
int savekeep_restore(void);
/* The saved game was moved away (New game): nothing is unfinished any more. */
void savekeep_forget(void);

#endif
