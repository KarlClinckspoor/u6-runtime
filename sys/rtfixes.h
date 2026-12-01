/* The fixes and the enhancements: port-only changes to the game, each off unless the player
 * turns it on (--fixes, --enhance, or fixes= and enhance= in the settings file). Off, the port
 * plays exactly as DOS does: the game's code tests them only in port-only lines (under
 * !__TURBOC__), so the DOS builds never see them. The set is chosen before the game starts and
 * never changes while it runs; a session played with them is recorded with them (replay.c's
 * format 5) and replays with them.
 *
 * The runtime keeps the parsing, the names and the recording's list (rtfixes.c); each game
 * gives the table (rt_flags: its fixes first, then its enhancements) and the enum of its bits
 * (Ultima VI: port/sys/fixes.h and fixes.c, docs/port/FIXES.md). */
#ifndef RT_FIXES_H
#define RT_FIXES_H
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>

enum { KIND_FIX, KIND_ENHANCE, KIND_ANY };

/* the game's table: entry i is bit i of enhance_on; entries 0..rt_fix_count-1 are fixes, the
 * rest up to rt_flag_count enhancements (at most 32 in all) */
typedef struct RtFlag {
	const char *name;
	const char *cr;      /* the code review's finding (CR-001), or "" for an enhancement */
	const char *about;
} RtFlag;
extern const RtFlag rt_flags[];
extern const int rt_fix_count, rt_flag_count;
#define RT_FLAG_MAX 32      /* the bits of enhance_on */

extern uint32_t enhance_on;     /* replay.c's name: the session's flags */

/* LIST ("all", "none", or names comma-separated, a "-" before a name turning it off) into
 * *mask, for the flags of KIND (KIND_FIX: --fixes, KIND_ENHANCE: --enhance, KIND_ANY: a
 * recording's); -1 (and a message) for an unknown name, *mask unchanged */
int fixes_parse(const char *list, uint32_t *mask, int kind);
/* MASK's names comma-separated ("" for none); replay.c writes them into a recording */
char *enhance_names(uint32_t mask, char *buf, int n);
/* --fixes list, --enhance list */
void fixes_list(FILE *f, int kind);
/* the fixes a recording was made with (format 5's chunk of stream 9) into *mask: 0, or -1
 * for a recording that names a fix this build lacks */
int fixes_from_recording(const char *path, uint32_t *mask);
/* one line on stderr when any is on */
void fixes_log(void);
/* the bits of KIND's flags */
uint32_t fixes_kind_mask(int kind);
/* flag I's name, finding ("" for an enhancement) and one-line description; its kind, or -1 past
 * the last (the settings screen's Fixes and Enhance tabs, ui/overlay.c) */
int fixes_info(int i, const char **name, const char **cr, const char **about);

#endif
