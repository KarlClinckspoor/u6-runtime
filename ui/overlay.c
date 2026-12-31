/* replaces nothing: the settings screen drawn over the game (overlay.h).
 *
 * F11 opens it at any time, F11 or Esc closes it. Up/Down move between rows (past the
 * first row: the tab bar), Left/Right change a value (on the tab bar: the tab), Enter
 * changes a value or runs an action, Tab goes to the next tab. The mouse works too: click
 * a tab, a row, or a place on a slider's bar. While it is open the game's clock is stopped (plat_clock_pause) and the
 * keys pressed go to the screen, not to the game. Every change is written to the settings
 * file at once.
 *
 * The Fixes and Enhance tabs choose the fixes of the original's faults and the enhancements
 * (rtfixes.h; the game's own list, e.g. Ultima VI's docs/port/FIXES.md) by writing fixes= and enhance= in the settings file.
 * They are fixed for a session (a recording carries them), so a change applies at the next
 * start; a row whose choice differs from the running session's says so.
 */
#include "overlay.h"
#include "settings.h"
#include "../platform/plat.h"
#include "../sys/rtfixes.h"
#include "../sys/savekeep.h"
#include "keymap.h"
#include "../include/rtgame.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { TAB_DISPLAY, TAB_SOUND, TAB_GAME, TAB_REPLAY, TAB_FIXES, TAB_ENHANCE, NTABS };
static const char *tab_names[NTABS] = {"Display", "Sound", "Game", "Replay", "Fixes", "Enhance"};

/* a tab's width on the bar: six fit in 320 pixels (the last ends at x 310) */
static int tab_width(int i) { return (int)strlen(tab_names[i]) * 8 + 4; }
#define TAB_GAP 2

/* the rows: at most MAX_ROWS in a tab, VIS_ROWS shown from row `top` (the list scrolls with the
   selected row; the Fixes tab has more than fit above the help) */
#define MAX_ROWS 100	/* the Keys page: every command (keymap.c has at most 96) and the two rows before them */
#define VIS_ROWS 10
static int top;

static const uint8_t *font;
static int open_now, want_open, tab, row = -1;
#define MENU_RECS 10	/* the recordings the Replay tab lists, the newest */
static char rec_names[MENU_RECS][64];
static int nrec;
static int confirm_new;	/* the New game row was chosen once: the next Enter does it */
static int confirm_back;	/* the same for the Previous save row */
/* the Keys page, in the Game tab's place: the game's commands and their keys (keymap.h) */
static int keys_page;
static int confirm_keys;	/* its Original keys row was chosen once */
static int capture = -1;	/* the command that gets the next key pressed */
static char note[160];		/* what the last key did, in the help's place until the next one */
static int map_opened;	/* the Open in Cartographer row was chosen: 1 opened, -1 it could not be */

/* colours, found in the game's palette at each draw */
static uint8_t c_black, c_dark, c_mid, c_light, c_white, c_hilite, c_bad;
static uint8_t dim_map[256];
static uint8_t last_pal[768];

static int key_queue[16], kq_head, kq_tail;
#define KQ_UNREADABLE 0x10000	/* a key the game gets no word for */
#define KQ_REPEAT 0x20000	/* Enter, held down */
static int enter_down;

static void (*idle_hook)(void);

int overlay_is_open(void) { return open_now; }
void overlay_set_idle_hook(void (*fn)(void)) { idle_hook = fn; }

static int key_hook(uint16_t bios_key, int down)
{
	int repeat = down && enter_down && bios_key >> 8 == 0x1C;
	if (bios_key >> 8 == 0x1C)
		enter_down = down;
	if (!down)
		return open_now;
	if ((bios_key >> 8) == 0x57) {	/* F11 */
		if (open_now)
			open_now = 0;
		else
			want_open = 1;
		return 1;
	}
	if (!open_now)
		return 0;
	if ((kq_tail + 1) % 16 != kq_head) {
		key_queue[kq_tail] = bios_key | (plat_key_is_readable() ? 0 : KQ_UNREADABLE) | (repeat ? KQ_REPEAT : 0);
		kq_tail = (kq_tail + 1) % 16;
	}
	return 1;
}

static int nearest(const uint8_t *pal, int r, int g, int b)
{
	int i, best = 0, bd = 1 << 30;
	for (i = 0; i < 256; i++) {
		int dr = pal[i * 3] - r, dg = pal[i * 3 + 1] - g, db = pal[i * 3 + 2] - b;
		int d = dr * dr * 3 + dg * dg * 4 + db * db * 2;
		if (d < bd) {
			bd = d;
			best = i;
		}
	}
	return best;
}

static void prepare_colours(const uint8_t *pal)
{
	int i;
	if (!memcmp(pal, last_pal, 768))
		return;
	memcpy(last_pal, pal, 768);
	c_black = (uint8_t)nearest(pal, 0, 0, 0);
	c_dark = (uint8_t)nearest(pal, 10, 10, 14);
	c_mid = (uint8_t)nearest(pal, 26, 26, 30);
	c_light = (uint8_t)nearest(pal, 44, 44, 46);
	c_white = (uint8_t)nearest(pal, 63, 63, 63);
	c_hilite = (uint8_t)nearest(pal, 63, 52, 10);
	c_bad = (uint8_t)nearest(pal, 63, 16, 16);
	for (i = 0; i < 256; i++)
		dim_map[i] = (uint8_t)nearest(pal, pal[i * 3] / 6, pal[i * 3 + 1] / 6, pal[i * 3 + 2] / 6);
}

/* The screen's own letters, for while the game's font is not there yet: Savage Empire and Martian
 * Dreams read theirs only once the game itself starts, after the title and the menu. The usual
 * 5x7 dot matrix, ' ' to '~', a byte a column, bit 0 the top row. */
static const uint8_t own_font[95][5] = {
	{0x00,0x00,0x00,0x00,0x00}, {0x00,0x00,0x5F,0x00,0x00}, {0x00,0x07,0x00,0x07,0x00}, {0x14,0x7F,0x14,0x7F,0x14},	/*  !"# */
	{0x24,0x2A,0x7F,0x2A,0x12}, {0x23,0x13,0x08,0x64,0x62}, {0x36,0x49,0x55,0x22,0x50}, {0x00,0x05,0x03,0x00,0x00},	/* $%&' */
	{0x00,0x1C,0x22,0x41,0x00}, {0x00,0x41,0x22,0x1C,0x00}, {0x14,0x08,0x3E,0x08,0x14}, {0x08,0x08,0x3E,0x08,0x08},	/* ()*+ */
	{0x00,0x50,0x30,0x00,0x00}, {0x08,0x08,0x08,0x08,0x08}, {0x00,0x60,0x60,0x00,0x00}, {0x20,0x10,0x08,0x04,0x02},	/* ,-./ */
	{0x3E,0x51,0x49,0x45,0x3E}, {0x00,0x42,0x7F,0x40,0x00}, {0x42,0x61,0x51,0x49,0x46}, {0x21,0x41,0x45,0x4B,0x31},	/* 0123 */
	{0x18,0x14,0x12,0x7F,0x10}, {0x27,0x45,0x45,0x45,0x39}, {0x3C,0x4A,0x49,0x49,0x30}, {0x01,0x71,0x09,0x05,0x03},	/* 4567 */
	{0x36,0x49,0x49,0x49,0x36}, {0x06,0x49,0x49,0x29,0x1E}, {0x00,0x36,0x36,0x00,0x00}, {0x00,0x56,0x36,0x00,0x00},	/* 89:; */
	{0x08,0x14,0x22,0x41,0x00}, {0x14,0x14,0x14,0x14,0x14}, {0x00,0x41,0x22,0x14,0x08}, {0x02,0x01,0x51,0x09,0x06},	/* <=>? */
	{0x32,0x49,0x79,0x41,0x3E}, {0x7E,0x11,0x11,0x11,0x7E}, {0x7F,0x49,0x49,0x49,0x36}, {0x3E,0x41,0x41,0x41,0x22},	/* @ABC */
	{0x7F,0x41,0x41,0x22,0x1C}, {0x7F,0x49,0x49,0x49,0x41}, {0x7F,0x09,0x09,0x09,0x01}, {0x3E,0x41,0x49,0x49,0x7A},	/* DEFG */
	{0x7F,0x08,0x08,0x08,0x7F}, {0x00,0x41,0x7F,0x41,0x00}, {0x20,0x40,0x41,0x3F,0x01}, {0x7F,0x08,0x14,0x22,0x41},	/* HIJK */
	{0x7F,0x40,0x40,0x40,0x40}, {0x7F,0x02,0x0C,0x02,0x7F}, {0x7F,0x04,0x08,0x10,0x7F}, {0x3E,0x41,0x41,0x41,0x3E},	/* LMNO */
	{0x7F,0x09,0x09,0x09,0x06}, {0x3E,0x41,0x51,0x21,0x5E}, {0x7F,0x09,0x19,0x29,0x46}, {0x46,0x49,0x49,0x49,0x31},	/* PQRS */
	{0x01,0x01,0x7F,0x01,0x01}, {0x3F,0x40,0x40,0x40,0x3F}, {0x1F,0x20,0x40,0x20,0x1F}, {0x3F,0x40,0x38,0x40,0x3F},	/* TUVW */
	{0x63,0x14,0x08,0x14,0x63}, {0x07,0x08,0x70,0x08,0x07}, {0x61,0x51,0x49,0x45,0x43}, {0x00,0x7F,0x41,0x41,0x00},	/* XYZ[ */
	{0x02,0x04,0x08,0x10,0x20}, {0x00,0x41,0x41,0x7F,0x00}, {0x04,0x02,0x01,0x02,0x04}, {0x40,0x40,0x40,0x40,0x40},	/* \]^_ */
	{0x00,0x01,0x02,0x04,0x00}, {0x20,0x54,0x54,0x54,0x78}, {0x7F,0x48,0x44,0x44,0x38}, {0x38,0x44,0x44,0x44,0x20},	/* `abc */
	{0x38,0x44,0x44,0x48,0x7F}, {0x38,0x54,0x54,0x54,0x18}, {0x08,0x7E,0x09,0x01,0x02}, {0x18,0xA4,0xA4,0xA4,0x7C},	/* defg */
	{0x7F,0x08,0x04,0x04,0x78}, {0x00,0x44,0x7D,0x40,0x00}, {0x40,0x80,0x84,0x7D,0x00}, {0x7F,0x10,0x28,0x44,0x00},	/* hijk */
	{0x00,0x41,0x7F,0x40,0x00}, {0x7C,0x04,0x18,0x04,0x78}, {0x7C,0x08,0x04,0x04,0x78}, {0x38,0x44,0x44,0x44,0x38},	/* lmno */
	{0xFC,0x24,0x24,0x24,0x18}, {0x18,0x24,0x24,0x18,0xFC}, {0x7C,0x08,0x04,0x04,0x08}, {0x48,0x54,0x54,0x54,0x20},	/* pqrs */
	{0x04,0x3F,0x44,0x40,0x20}, {0x3C,0x40,0x40,0x20,0x7C}, {0x1C,0x20,0x40,0x20,0x1C}, {0x3C,0x40,0x30,0x40,0x3C},	/* tuvw */
	{0x44,0x28,0x10,0x28,0x44}, {0x1C,0xA0,0xA0,0xA0,0x7C}, {0x44,0x64,0x54,0x4C,0x44}, {0x00,0x08,0x36,0x41,0x00},	/* xyz{ */
	{0x00,0x00,0x7F,0x00,0x00}, {0x00,0x41,0x36,0x08,0x00}, {0x08,0x04,0x08,0x10,0x08}					/* |}~ */
};

/* row R of character CH: the game's font, or the screen's own while the game's has no letters */
static uint8_t glyph_row(unsigned char ch, int r)
{
	static const uint8_t none[26 * 8];
	uint8_t bits = 0;
	int c;
	if (font && memcmp(font + 'A' * 8, none, sizeof none))
		return font[ch * 8 + r];
	if (ch < ' ' || ch > '~')
		return 0;
	for (c = 0; c < 5; c++)
		if (own_font[ch - ' '][c] >> r & 1)
			bits |= (uint8_t)(0x40 >> c);
	return bits;
}

static void put_char(uint8_t *fb, int x, int y, unsigned char ch, uint8_t colour)
{
	int r, c;
	for (r = 0; r < 8; r++) {
		uint8_t bits = glyph_row(ch, r);
		for (c = 0; c < 8; c++)
			if (bits & (0x80 >> c)) {
				int px = x + c, py = y + r;
				if (px >= 0 && px < 320 && py >= 0 && py < 200)
					fb[py * 320 + px] = colour;
			}
	}
}

static void put_text(uint8_t *fb, int x, int y, const char *s, uint8_t colour, int maxchars)
{
	int i;
	for (i = 0; s[i] && i < maxchars; i++)
		put_char(fb, x + i * 8, y, (unsigned char)s[i], colour);
}

static void fill(uint8_t *fb, int x0, int y0, int w, int h, uint8_t colour)
{
	int x, y;
	for (y = y0; y < y0 + h && y < 200; y++)
		for (x = x0; x < x0 + w && x < 320; x++)
			if (x >= 0 && y >= 0)
				fb[y * 320 + x] = colour;
}

/* ---- the rows of each tab ---- */
typedef struct Row {
	char label[40];
	char value[40];
	const char *help;
	int kind;	/* 0 value, 1 action, 2 text only */
	int id;
	int bar;	/* a slider: 1 + how full its bar is, 0..100; 0: no bar */
} Row;

/* a slider's bar, beside its value */
#define BAR_X 232
#define BAR_W 80

/* the Game speed slider's stops, in percent */
static const int game_speeds[] = {100, 125, 150, 200, 300, 400, 600, 800};
#define NSPEEDS ((int)(sizeof game_speeds / sizeof *game_speeds))

/* the Map animation limit's, in frames a second; 0: Off */
static const int map_limits[] = {0, 10, 15, 20, 25, 30, 40, 50, 60, 70};
#define NLIMITS ((int)(sizeof map_limits / sizeof *map_limits))

/* the one of N STOPS nearest to V (one written by hand may be none of them) */
static int stop_near(const int *stops, int n, int v)
{
	int i, best = 0;
	for (i = 1; i < n; i++)
		if (abs(stops[i] - v) < abs(stops[best] - v))
			best = i;
	return best;
}

/* the next stop above (dir 1) or below (-1) V, or the end one; Enter (0): the next above, and from
   the last back to the first, as the volumes do */
static int step_stop(const int *stops, int n, int v, int dir)
{
	int i;
	if (dir < 0) {
		for (i = n - 1; i > 0 && stops[i] >= v; i--)
			;
	} else {
		for (i = 0; i < n && stops[i] <= v; i++)
			;
		if (i == n)
			i = dir ? n - 1 : 0;
	}
	return stops[i];
}

enum {
	R_FULLSCREEN, R_SCALE, R_ASPECT, R_INTEGER, R_SOUND, R_VOLUME, R_MUSIC, R_MUSICVOL, R_STARTMENU, R_FOLDER, R_RECORDING,
	R_JOURNEY, R_GAMESPEED, R_IDLEPACE, R_WAKEKEY, R_MAPLIMIT, R_MAP, R_ATSTART, R_KEYS, R_BACKUP, R_NEWGAME, R_VERSION, R_STATUS, R_SPEED, R_TAKEOVER, R_REC0,
	R_ALLFIXES = R_REC0 + MENU_RECS, R_ALLENH, R_FLAG0,	/* R_FLAG0 + i: flag i of fixes.h */
	R_KEYSBACK = R_FLAG0 + RT_FLAG_MAX, R_KEYSRESET, R_COMMAND0	/* + i: command i of rt_game.commands */
};

/* the flags the settings file chooses (what the next start gets, without --fixes/--enhance) */
static uint32_t saved_flags(void)
{
	uint32_t m = 0;
	if (fixes_parse(settings.fixes, &m, KIND_FIX) != 0)
		m &= ~fixes_kind_mask(KIND_FIX);
	if (fixes_parse(settings.enhance, &m, KIND_ENHANCE) != 0)
		m &= ~fixes_kind_mask(KIND_ENHANCE);
	return m;
}

/* MASK's flags of KIND written as fixes= or enhance= ("all" when all are on) */
static void save_flags(uint32_t mask, int kind)
{
	uint32_t all = fixes_kind_mask(kind), m = mask & all;
	char *dst = kind == KIND_FIX ? settings.fixes : settings.enhance;
	if (m == all)
		snprintf(dst, sizeof settings.fixes, "all");
	else
		enhance_names(m, dst, (int)sizeof settings.fixes);	/* enhance[] is as long */
}

/* the rows of the Fixes or Enhance tab: one to turn all on or off, then one a flag */
static int flag_rows(Row *rows, int n, int kind)
{
	uint32_t saved = saved_flags(), all = fixes_kind_mask(kind);
	const char *name, *cr, *about;
	int i;
	snprintf(rows[n].label, 40, "%s", kind == KIND_FIX ? "All fixes" : "All enhancements");
	snprintf(rows[n].value, 40, "%s", (saved & all) == all ? "All on" : (saved & all) ? "Some on" : "All off");
	rows[n].bar = 0;
	rows[n].help = kind == KIND_FIX
		? "Off, the port plays exactly as DOS does. A change applies at the next start; a recording keeps its own."
		: "Changes to what the original does by design. A change applies at the next start; a recording keeps its own.";
	rows[n].kind = 0;
	rows[n].id = kind == KIND_FIX ? R_ALLFIXES : R_ALLENH;
	n++;
	for (i = 0; fixes_info(i, &name, &cr, &about) >= 0; i++) {
		static char help[RT_FLAG_MAX][160];
		int on = (saved >> i) & 1u, now = (enhance_on >> i) & 1u;
		if (fixes_info(i, 0, 0, 0) != kind)
			continue;
		snprintf(rows[n].label, 40, "%s", name);
		snprintf(rows[n].value, 40, "%s%s", on ? "On" : "Off", on != now ? ", next start" : "");
		snprintf(help[i], sizeof help[i], "%c%s%s%s%s.", about[0] >= 'a' && about[0] <= 'z' ? about[0] - 32 : about[0],
			about + 1, cr[0] ? " (" : "", cr, cr[0] ? ")" : "");
		rows[n].help = help[i];
		rows[n].kind = rows[n].bar = 0;
		rows[n].id = R_FLAG0 + i;
		n++;
	}
	return n;
}

static int build_rows(Row *rows);

/* the Keys page's rows */
static int key_rows(Row *rows)
{
	static char help[120];
	int i, n = 0, count = keymap_count();
#define ROW(l, v, h, k, i_) do { snprintf(rows[n].label, 40, "%s", l); snprintf(rows[n].value, 40, "%s", v); \
	rows[n].help = h; rows[n].kind = k; rows[n].id = i_; rows[n].bar = 0; n++; } while (0)
	char buf[40];
	ROW("Back to the Game tab", "<", "Also Esc. While aiming, a command's key again confirms, unless it has a meaning there (arrows, digits, Tab).", 1, R_KEYSBACK);
	snprintf(buf, sizeof buf, keymap_changed() ? "%d changed" : "In use", keymap_changed());
	ROW("Original keys", confirm_keys ? "Sure? Enter" : buf, "Every command gets the original game's key again.", 1, R_KEYSRESET);
	for (i = 0; i < count && n < MAX_ROWS; i++) {
		const char *h = "Enter, then press the new key. If another command has that key, the two are swapped.";
		if (capture == i)
			h = "Press the new key. If another command has that key, the two are swapped. Esc: no change.";
		else if (i == row - 2 && keymap_key(i) != rt_game.commands[i].key) {
			snprintf(help, sizeof help, "Enter, then press the new key. Delete: the original key again, %s.", keymap_name(rt_game.commands[i].key));
			h = help;
		}
		ROW(rt_game.commands[i].name, capture == i ? "Press a key" : keymap_name(keymap_key(i)), h, 1, R_COMMAND0 + i);
	}
	return n;
#undef ROW
}

static void give_key(int i, int key)
{
	char old[24], now[24];
	int had = keymap_key(i), other;
	capture = -1;
	if (had == key)
		return;
	snprintf(now, sizeof now, "%s", keymap_name(key));	/* (a name is there until the next one) */
	snprintf(old, sizeof old, "%s", keymap_name(had));
	other = keymap_give(i, key);
	if (other >= 0)
		snprintf(note, sizeof note, "%s: %s. %s had that key and now has %s.", rt_game.commands[i].name, now, rt_game.commands[other].name, old);
	else if (had == rt_game.commands[i].key)
		snprintf(note, sizeof note, "%s: %s. %s does nothing now.", rt_game.commands[i].name, now, old);
	else
		snprintf(note, sizeof note, "%s: %s.", rt_game.commands[i].name, now);
	keymap_save(settings.keys, sizeof settings.keys);
	settings_save();
}

static void leave_keys(void)	/* the page, for the Game tab's Keys row */
{
	Row rows[MAX_ROWS];
	int i, n;
	keys_page = 0;
	capture = -1;
	n = build_rows(rows);
	for (i = 0; i < n; i++)
		if (rows[i].id == R_KEYS)
			row = i;
}

static int build_rows(Row *rows)
{
	int n = 0, i;
#define ROW(l, v, h, k, i_) do { snprintf(rows[n].label, 40, "%s", l); snprintf(rows[n].value, 40, "%s", v); \
	rows[n].help = h; rows[n].kind = k; rows[n].id = i_; rows[n].bar = 0; n++; } while (0)
#define SLIDER(percent) (rows[n - 1].bar = 1 + (percent))	/* the row just added is one */
	char buf[40];
	if (keys_page && tab == TAB_GAME)
		return key_rows(rows);
	switch (tab) {
	case TAB_DISPLAY:
		ROW("Fullscreen", settings.fullscreen ? "On" : "Off", "Fullscreen or a window (also Alt+Enter).", 0, R_FULLSCREEN);
		snprintf(buf, sizeof buf, "%dx", settings.scale);
		ROW("Window scale", buf, "The window's size as a multiple of 320x200.", 0, R_SCALE);
		ROW("4:3 aspect", settings.aspect ? "On" : "Off", "Shows the 200 lines as 240, as on a 4:3 CRT; off gives square pixels.", 0, R_ASPECT);
		ROW("Whole-number scaling", settings.integer_scale ? "On" : "Off", "Scales by whole multiples only; off scales freely to fit.", 0, R_INTEGER);
		if (rt_game.version)	/* on the tab the screen opens with */
			ROW("Version", rt_game.version, "This port's version: name it when you report a bug.", 2, R_VERSION);
		break;
	case TAB_SOUND:
		ROW("Sound effects", settings.sound ? "On" : "Off", "The PC speaker effects.", 0, R_SOUND);
		snprintf(buf, sizeof buf, "%d", settings.volume);
		ROW("Effects volume", buf, "0 to 100.", 0, R_VOLUME);
		SLIDER(settings.volume);
		ROW("Music", settings.music ? "On" : "Off", "The AdLib music, on an emulated OPL2.", 0, R_MUSIC);
		snprintf(buf, sizeof buf, "%d", settings.music_volume);
		ROW("Music volume", buf, "0 to 100.", 0, R_MUSICVOL);
		SLIDER(settings.music_volume);
		break;
	case TAB_GAME: {
		const char *d = settings.data[0] ? settings.data : "(not set)";
		size_t len = strlen(d);
		char tail[20];
		if (rt_game.game_speed_help) {
			snprintf(buf, sizeof buf, "%d%%", settings.game_speed);
			ROW("Game speed", buf, rt_game.game_speed_help, 0, R_GAMESPEED);
			SLIDER(stop_near(game_speeds, NSPEEDS, settings.game_speed) * 100 / (NSPEEDS - 1));
		}
		if (rt_game.idle_pace_help)
			ROW("Idle at normal pace", settings.idle_normal ? "On" : "Off", rt_game.idle_pace_help, 0, R_IDLEPACE);
		if (rt_game.wake_key_help)
			ROW("Wake on key", settings.wake_on_key ? "On" : "Off", rt_game.wake_key_help, 0, R_WAKEKEY);
		if (rt_game.map_limit_help) {
			if (settings.map_limit)
				snprintf(buf, sizeof buf, "%d/s", settings.map_limit);
			else
				snprintf(buf, sizeof buf, "Off");
			ROW("Map animation limit", buf, rt_game.map_limit_help, 0, R_MAPLIMIT);
			SLIDER(stop_near(map_limits, NLIMITS, settings.map_limit) * 100 / (NLIMITS - 1));
		}
		snprintf(tail, sizeof tail, "%s%s", len > 15 ? ".." : "", len > 15 ? d + len - 13 : d);
		ROW("Game folder", tail, rt_game.folder_help, 2, R_FOLDER);
		ROW("Record sessions", settings.recording ? "On" : "Off", rt_game.recording_help ? rt_game.recording_help
			: "Each session's inputs go to recordings/ in the home folder (newest five kept). Next start.", 0, R_RECORDING);
		if (rt_game.journey_help)
			ROW("Hero's journey", settings.journey ? "On" : "Off", rt_game.journey_help, 0, R_JOURNEY);
		if (rt_game.open_map)
			ROW("Open in Cartographer", map_opened == 0 ? ">" : map_opened > 0 ? "Opened" : "No browser",
				"The game's maps in your browser (a web page), with the Hero's journey of this session, or else of the last.", 1, R_MAP);
		ROW("Main menu at start", settings.start_menu ? "On" : "Off", rt_game.start_menu_help, 0, R_STARTMENU);
		ROW("Show this at start", settings.settings_at_start ? "On" : "Off", "Opens this screen before the game starts.", 0, R_ATSTART);
		if (keymap_count()) {
			snprintf(buf, sizeof buf, keymap_changed() ? "%d changed >" : "Original >", keymap_changed());
			ROW("Keys", buf, "Your own keys for the game's commands. Typing, answers and menus keep the original ones.", 1, R_KEYS);
		}
		if (session_can_start_new_game() && savekeep_time(buf, sizeof buf))
			ROW("Back to previous save", confirm_back ? "Sure? Enter" : buf, savekeep_unfinished()
				? "Your last save was cut short, so it may be broken. Enter, twice: back to the complete save before it."
				: "The save before your last one. What you did since is lost; the save it replaces goes to backups/.", 1, R_BACKUP);
		if (session_can_start_new_game())
			ROW("New game", confirm_new ? "Sure? Enter" : ">", "Starts over from the game folder's saved game (a new character if it has none). Yours goes to backups/.", 1, R_NEWGAME);
		break;
	}
	case TAB_REPLAY:
		ROW(session_status(), "", "Recording: this session is being recorded. Replaying: the game plays a recording back.", 2, R_STATUS);
		if (session_is_replaying()) {
			int s = session_replay_speed();
			if (s)
				snprintf(buf, sizeof buf, "%dx", s);
			else
				snprintf(buf, sizeof buf, "Max");
			ROW("Replay speed", buf, "How fast the recording plays back.", 0, R_SPEED);
			ROW("Take over", ">", "Stop the replay here and play on from this moment.", 1, R_TAKEOVER);
		}
		nrec = session_recordings(rec_names, MENU_RECS);
		for (i = 0; i < nrec; i++)
			ROW("Replay", rec_names[i], "Restarts the port and plays this recording from its saved game.", 1, R_REC0 + i);
		break;
	case TAB_FIXES:
		n = flag_rows(rows, n, KIND_FIX);
		break;
	case TAB_ENHANCE:
		n = flag_rows(rows, n, KIND_ENHANCE);
		break;
	}
#undef SLIDER
#undef ROW
	return n;
}

static void change(Row *r, int dir)
{
	static const int speeds[] = {1, 2, 4, 8, 0};
	int i;
	if (r->id != R_NEWGAME)
		confirm_new = 0;
	if (r->id != R_BACKUP)
		confirm_back = 0;
	if (r->id != R_KEYSRESET)
		confirm_keys = 0;
	if (r->id >= R_COMMAND0) {
		capture = r->id - R_COMMAND0;
		return;
	}
	switch (r->id) {
	case R_KEYS:
		keys_page = 1;
		row = 2;
		top = 0;
		return;
	case R_KEYSBACK:
		leave_keys();
		return;
	case R_KEYSRESET:
		if (!keymap_changed())
			return;
		if (!confirm_keys) {
			confirm_keys = 1;
			return;
		}
		confirm_keys = 0;
		keymap_reset();
		settings.keys[0] = 0;
		break;
	case R_FULLSCREEN: settings.fullscreen = !settings.fullscreen; break;
	case R_SCALE: settings.scale += dir ? dir : 1; if (settings.scale > 8) settings.scale = 1; if (settings.scale < 1) settings.scale = 8; break;
	case R_ASPECT: settings.aspect = !settings.aspect; break;
	case R_INTEGER: settings.integer_scale = !settings.integer_scale; break;
	case R_SOUND: settings.sound = !settings.sound; break;
	case R_VOLUME: settings.volume += (dir ? dir : 1) * 10; if (settings.volume > 100) settings.volume = dir ? 100 : 0; if (settings.volume < 0) settings.volume = 0; break;
	case R_MUSIC: settings.music = !settings.music; break;
	case R_MUSICVOL: settings.music_volume += (dir ? dir : 1) * 10; if (settings.music_volume > 100) settings.music_volume = dir ? 100 : 0; if (settings.music_volume < 0) settings.music_volume = 0; break;
	case R_STARTMENU: settings.start_menu = !settings.start_menu; break;
	case R_RECORDING: settings.recording = !settings.recording; break;
	case R_JOURNEY: settings.journey = !settings.journey; break;
	case R_GAMESPEED: settings.game_speed = step_stop(game_speeds, NSPEEDS, settings.game_speed, dir); break;
	case R_MAPLIMIT: settings.map_limit = step_stop(map_limits, NLIMITS, settings.map_limit, dir); break;
	case R_IDLEPACE: settings.idle_normal = !settings.idle_normal; break;
	case R_WAKEKEY: settings.wake_on_key = !settings.wake_on_key; break;
	case R_MAP: map_opened = rt_game.open_map() == 0 ? 1 : -1; return;
	case R_ATSTART: settings.settings_at_start = !settings.settings_at_start; break;
	case R_SPEED:
		for (i = 0; i < 5 && speeds[i] != session_replay_speed(); i++)
			;
		i = (i + (dir < 0 ? 4 : 1)) % 5;
		session_set_replay_speed(speeds[i]);
		return;
	case R_NEWGAME:
		if (!confirm_new) {
			confirm_new = 1;
			return;
		}
		session_new_game();
		return;
	case R_BACKUP:
		if (!confirm_back) {
			confirm_back = 1;
			return;
		}
		confirm_back = 0;
		session_previous_save();
		return;
	case R_TAKEOVER:
		session_take_over();
		open_now = 0;
		return;
	case R_ALLFIXES:
	case R_ALLENH: {
		int kind = r->id == R_ALLFIXES ? KIND_FIX : KIND_ENHANCE;
		uint32_t all = fixes_kind_mask(kind), m = saved_flags();
		save_flags((m & all) == all ? 0 : all, kind);	/* all on unless all are on already */
		break;
	}
	default:
		if (r->id >= R_FLAG0 && r->id < R_FLAG0 + rt_flag_count) {
			int i = r->id - R_FLAG0;
			save_flags(saved_flags() ^ (1u << i), fixes_info(i, 0, 0, 0));
			break;
		}
		if (r->id >= R_REC0) {
			session_play_recording(rec_names[r->id - R_REC0]);
			return;
		}
		return;
	}
	settings_save();
	session_apply_settings();
}

/* a click at X on a slider's bar: the volume to the nearest ten, the others to the nearest stop */
static void slide(const Row *r, int x)
{
	int last = r->id == R_GAMESPEED ? NSPEEDS - 1 : r->id == R_MAPLIMIT ? NLIMITS - 1 : 10, i = ((x - BAR_X) * last + BAR_W / 2) / BAR_W;
	i = i < 0 ? 0 : i > last ? last : i;
	switch (r->id) {
	case R_VOLUME: settings.volume = i * 10; break;
	case R_MUSICVOL: settings.music_volume = i * 10; break;
	case R_GAMESPEED: settings.game_speed = game_speeds[i]; break;
	case R_MAPLIMIT: settings.map_limit = map_limits[i]; break;
	}
	settings_save();
	session_apply_settings();
}

static void draw_bar(uint8_t *fb, int y, int percent, int selected)
{
	int x = percent * (BAR_W - 4) / 100;
	fill(fb, BAR_X, y + 2, BAR_W, 3, selected ? c_dark : c_mid);
	fill(fb, BAR_X, y + 2, x, 3, selected ? c_hilite : c_light);
	fill(fb, BAR_X + x, y, 4, 7, c_white);
}

static void draw(uint8_t *fb, uint8_t *pal)
{
	Row rows[MAX_ROWS];
	int n, i, x;
	if (!open_now) {
		if (session_is_replaying()) {	/* a small mark while a recording plays */
			prepare_colours(pal);
			put_text(fb, 320 - 7 * 8 - 1, 1, "REPLAY", c_hilite, 6);
		}
		return;
	}
	prepare_colours(pal);
	for (i = 0; i < 320 * 200; i++)
		fb[i] = dim_map[fb[i]];
	fill(fb, 0, 0, 320, 11, c_dark);
	put_text(fb, 4, 2, rt_game.settings_title, c_white, 30);
	put_text(fb, 320 - 4 - 9 * 8, 2, "F11 close", c_light, 9);
	x = 4;
	for (i = 0; i < NTABS; i++) {
		int w = tab_width(i);
		fill(fb, x, 16, w, 12, i == tab ? (row < 0 ? c_hilite : c_mid) : c_dark);
		put_text(fb, x + 2, 18, tab_names[i], i == tab && row < 0 ? c_black : c_white, 12);
		x += w + TAB_GAP;
	}
	n = build_rows(rows);
	if (row >= n)
		row = n - 1;
	{
		static int shown_tab = -1;	/* another tab: from its first row */
		int page = tab + (keys_page ? NTABS : 0);
		if (page != shown_tab)
			top = 0;
		shown_tab = page;
	}
	if (row >= 0 && row < top)
		top = row;
	if (row >= top + VIS_ROWS)
		top = row - VIS_ROWS + 1;
	if (top > n - VIS_ROWS)
		top = n - VIS_ROWS;
	if (top < 0)
		top = 0;
	for (i = top; i < n && i < top + VIS_ROWS; i++) {
		int y = 36 + (i - top) * 12;
		if (i == row)
			fill(fb, 2, y - 2, 316, 12, c_mid);
		put_text(fb, 8, y, rows[i].label, rows[i].kind == 2 ? c_light : c_white, 22);
		put_text(fb, 8 + 23 * 8, y, rows[i].value, i == row ? c_hilite : c_light, 15);
		if (rows[i].bar)
			draw_bar(fb, y, rows[i].bar - 1, i == row);
	}
	if (n > VIS_ROWS) {	/* which rows are shown, under the last */
		char more[24];
		int len = snprintf(more, sizeof more, "%d-%d of %d", top + 1, top + VIS_ROWS, n);
		put_text(fb, 312 - len * 8, 36 + VIS_ROWS * 12, more, c_light, 23);
	}
	if (row >= 0 && row < n && rows[row].help) {	/* the help, wrapped */
		const char *h = note[0] ? note : rows[row].help;
		int y = 200 - 34, len;
		while (*h && y < 196) {
			len = (int)strlen(h);
			if (len > 38) {
				len = 38;
				while (len > 0 && h[len] != ' ')
					len--;
				if (len == 0)
					len = 38;
			}
			{
				char line[40];
				memcpy(line, h, (size_t)len);
				line[len] = 0;
				put_text(fb, 8, y, line, c_light, 38);
			}
			h += len;
			while (*h == ' ')
				h++;
			y += 10;
		}
	}
}

/* the key for the command that waits for one */
static void capture_key(int key)
{
	int code = keymap_code((uint16_t)key), scan = key >> 8 & 0xFF;
	if (key & KQ_REPEAT || !scan)	/* the Enter that chose the row; Ctrl or Alt alone */
		return;
	if (scan == 0x01) {
		capture = -1;
		snprintf(note, sizeof note, "No change.");
	} else if (key & KQ_UNREADABLE || !keymap_name(code))
		snprintf(note, sizeof note, "That key cannot be used. Press another one, or Esc for no change.");
	else {
		note[0] = 0;
		give_key(capture, code);
	}
}

static void handle_key(int key)
{
	Row rows[MAX_ROWS];
	int n = build_rows(rows), scan = key >> 8 & 0xFF;
	if (capture >= 0) {
		capture_key(key);
		return;
	}
	if (scan)
		note[0] = 0;
	if (row >= n)	/* the rows can become fewer while one is selected (a replay ends) */
		row = n - 1;
	if (scan != 0x1C)
		confirm_new = confirm_back = confirm_keys = map_opened = 0;
	switch (scan) {
	case 0x01:	/* Esc */
		if (keys_page)
			leave_keys();
		else
			open_now = 0;
		break;
	case 0x0F:	/* Tab */
		keys_page = 0;
		tab = (tab + 1) % NTABS;
		row = -1;
		break;
	case 0x48:	/* up */
		row = row < 0 || (keys_page && row == 0) ? n - 1 : row - 1;
		break;
	case 0x50:	/* down */
		row = row < n - 1 ? row + 1 : keys_page ? 0 : -1;
		break;
	case 0x49:	/* Page Up, Page Down, Home, End */
		row = row > VIS_ROWS - 1 ? row - (VIS_ROWS - 1) : 0;
		break;
	case 0x51:
		row = (row < 0 ? 0 : row) + VIS_ROWS - 1;
		if (row > n - 1)
			row = n - 1;
		break;
	case 0x47:
		row = 0;
		break;
	case 0x4F:
		row = n - 1;
		break;
	case 0x53:	/* Delete */
		if (row >= 0 && rows[row].id >= R_COMMAND0)
			give_key(rows[row].id - R_COMMAND0, rt_game.commands[rows[row].id - R_COMMAND0].key);
		break;
	case 0x4B:	/* left */
		if (row < 0) tab = (tab + NTABS - 1) % NTABS;
		else if (rows[row].kind == 0) change(&rows[row], -1);
		break;
	case 0x4D:	/* right */
		if (row < 0) tab = (tab + 1) % NTABS;
		else if (rows[row].kind == 0) change(&rows[row], 1);
		break;
	case 0x1C:	/* Enter */
		if (row >= 0 && rows[row].kind != 2) change(&rows[row], 0);
		else if (row < 0) row = 0;
		break;
	default:
		break;
	}
}

static void handle_click(int16_t mx, int16_t my)
{
	Row rows[MAX_ROWS];
	int n = build_rows(rows), i, x = 4;
	capture = -1;
	note[0] = 0;
	if (my < 36 - 2)	/* off the rows: "Sure?" is asked again */
		confirm_new = confirm_back = confirm_keys = 0;
	if (my >= 16 && my < 28) {
		for (i = 0; i < NTABS; i++) {
			int w = tab_width(i);
			if (mx >= x && mx < x + w) {
				tab = i;
				row = -1;
				keys_page = 0;
			}
			x += w + TAB_GAP;
		}
		return;
	}
	for (i = top; i < n && i < top + VIS_ROWS; i++) {
		int y = 36 + (i - top) * 12;
		if (my >= y - 2 && my < y + 10) {
			row = i;
			if (rows[i].bar && mx >= BAR_X - 4)
				slide(&rows[i], mx);
			else if (rows[i].kind != 2)
				change(&rows[i], 0);
		}
	}
}

void overlay_run_modal(void)
{
	uint16_t prev_buttons = 0xffff;
	open_now = 1;
	confirm_new = confirm_back = confirm_keys = keys_page = 0;
	capture = -1;
	note[0] = 0;
	want_open = 0;
	plat_clock_pause(1);
	plat_video_dirty();
	while (open_now && !plat_quit_requested()) {
		int16_t mx, my;
		uint16_t b;
		plat_pump();
		if (idle_hook)
			idle_hook();
		while (kq_head != kq_tail) {
			handle_key(key_queue[kq_head]);
			kq_head = (kq_head + 1) % 16;
			plat_video_dirty();
		}
		plat_mouse_raw(&mx, &my, &b);
		if (prev_buttons != 0xffff && (b & 1) && !(prev_buttons & 1)) {
			handle_click(mx, my);
			plat_video_dirty();
		}
		prev_buttons = b;
		plat_video_dirty();
		plat_sleep_ms(15);
	}
	open_now = 0;
	plat_clock_pause(0);
	plat_video_dirty();
}

int overlay_show_backup(void)
{
	Row rows[MAX_ROWS];
	int n, i;
	if (!savekeep_unfinished() || !savekeep_time(0, 0))
		return 0;
	tab = TAB_GAME;
	keys_page = 0;
	n = build_rows(rows);
	for (i = 0; i < n; i++)
		if (rows[i].id == R_BACKUP)
			row = i;
	return 1;
}

/* after a save that failed just now (a full disk), at the game's next look at the keyboard: its own
 * "Disk full" question repeats for as long as the disk is, and no turn ends */
static void check_save(void)
{
	if (savekeep_failed_now() && overlay_show_backup())
		want_open = 1;
}

void overlay_pump_hook(void)
{
	check_save();
	if (want_open && !open_now)
		overlay_run_modal();
}

/* Alt+Enter: the same as the Fullscreen row, which the platform has already applied */
static void fullscreen_changed(int on)
{
	settings.fullscreen = on;
	settings_save();
}

void overlay_init(const uint8_t *f)
{
	font = f;
	plat_set_fullscreen_hook(fullscreen_changed);
	plat_set_key_hook(key_hook);
	plat_set_draw_hook(draw);
	plat_set_pump_hook(overlay_pump_hook);
}
