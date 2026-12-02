/* The Worlds of Ultima layer of the runtime (runtime/wou): what its files share. */
#ifndef WOU_H
#define WOU_H

/* getenv of the game's own variable NAME_SUFFIX, NAME being rt_game.name in upper case
 * (Savage Empire: wou_getenv("FFMPEG") reads SE_FFMPEG; Martian Dreams: MD_FFMPEG) */
const char *wou_getenv(const char *suffix);

#endif
