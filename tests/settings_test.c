/* The settings screen's Fixes and Enhance tabs against the settings file (tests/run.sh): with all
 * of a kind on, each one turned off in turn by the screen's own code is saved, read back as the
 * next start reads it, and must be all but that one. Also the lists older versions wrote, the ones
 * they cut short included, and the screen's own letters. And the sliders: the volumes and, with
 * -DPACE (a game that has them), the game speed and the two rows beside it, and the version's row.
 *
 *   settings_test HOME [FB]     HOME: a scratch folder; FB: the screen drawn with no game font is
 *                               written there, 320x200 as a .ppm
 * Built with a game's fixes table (-DGAME_FIXES), or else with 32 flags of the longest names. */
#include "../ui/overlay.c"
#include <stdlib.h>

#ifdef PACE	/* a small game's commands (the Keys page) */
static int waits = 1;
static int command_wait(void) { return waits; }
static int aimed;	/* the own key of the command being aimed */
static int command_aimed(int key) { return key == 'S' ? 0 : aimed; }	/* S: the game's own question */
static const RtCommand test_commands[] = {{"Attack", 'A'}, {"Cast", 'C'}, {"Walk up", 0x148}, {"Save", 19}, {"Show member 1", 0x13B}, {"Pass", ' '},
	{"Exit", 0x12D}, {"Look", 'L'}, {"Get", 'G'}, {"Drop", 'D'}, {"Use", 'U'}, {"Talk", 'T'}, {0, 0}};
#endif

const RtGame rt_game = {.name = "test", .cfg_file = "test.cfg", .cfg_heading = "test", .settings_title = "Settings (test)",
	.folder_help = "The game's folder.", .start_menu_help = "Starts with the menu.", .fixes_doc = "FIXES.md",
	.journey_help = "Logs the journey.",
#ifdef PACE	/* a game whose clock obeys the pace settings; without them, one that has not the rows */
	.game_speed_help = "Speed.", .idle_pace_help = "Idle.", .wake_key_help = "Wake.",
	.map_limit_help = "Limit.",
	.version = "1.2 beta 3",
	.commands = test_commands, .command_wait = command_wait, .command_aimed = command_aimed
#endif
	};

#ifndef GAME_FIXES
/* 31 characters each: the last one tells them apart */
#define N(c) {"a-name-of-thirty-one-character" c, "CR-001", "a fix"}
#define E(c) {"an-other-of-thirty-one-charact" c, "", "an enhancement"}
const RtFlag rt_flags[32] = {
	N("a"), N("b"), N("c"), N("d"), N("e"), N("f"), N("g"), N("h"), N("i"), N("j"), N("k"), N("l"), N("m"), N("n"), N("o"), N("p"),
	N("q"), N("r"), N("s"), N("t"), N("u"), N("v"), N("w"), N("x"), N("y"), N("z"), N("0"), N("1"), N("2"), N("3"), E("a"), E("b")};
const int rt_fix_count = 30, rt_flag_count = 32;
#endif

/* what the screen asks of the platform and the session */
void plat_set_key_hook(int (*h)(uint16_t, int)) { (void)h; }
static int readable = 1;
int plat_key_is_readable(void) { return readable; }
void plat_set_draw_hook(void (*h)(uint8_t *, uint8_t *)) { (void)h; }
void plat_set_pump_hook(void (*h)(void)) { (void)h; }
static void (*alt_enter)(int);
void plat_set_fullscreen_hook(void (*h)(int)) { alt_enter = h; }
void plat_clock_pause(int on) { (void)on; }
void plat_video_dirty(void) {}
void plat_pump(void) {}
void plat_sleep_ms(uint32_t ms) { (void)ms; }
int plat_quit_requested(void) { return 1; }
void plat_mouse_raw(int16_t *x, int16_t *y, uint16_t *b) { *x = *y = 0; *b = 0; }
int session_is_replaying(void) { return 0; }
int session_is_recording(void) { return 0; }
const char *session_status(void) { return "Not recording"; }
int session_recordings(char names[][64], int max) { (void)names; (void)max; return 0; }
void session_play_recording(const char *name) { (void)name; }
void session_take_over(void) {}
int session_replay_speed(void) { return 1; }
void session_set_replay_speed(int s) { (void)s; }
static int applied;
void session_apply_settings(void) { applied++; }
static int can_new, new_games;
int session_can_start_new_game(void) { return can_new; }
void session_new_game(void) { new_games++; }

static int have_backup, half_saved, saves_failed, went_back;
int savekeep_time(char *when, size_t size) { if (have_backup && when) snprintf(when, size, "Dec 31, 14:05"); return have_backup; }
int savekeep_unfinished(void) { return half_saved; }
int savekeep_failed_now(void) { int r = saves_failed; saves_failed = 0; return r; }
void session_previous_save(void) { went_back++; }

static int bad;
#define CHECK(c, ...) do { if (!(c)) { bad++; printf("FAILED line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* the next start: the file read into fresh settings, then parsed as the games' main does */
static int restart(const char *home, uint32_t *m)
{
	settings_defaults();
	*m = 0;
	if (!settings_load(home))
		return -1;
	return fixes_parse(settings.fixes, m, KIND_FIX) != 0 || fixes_parse(settings.enhance, m, KIND_ENHANCE) != 0 ? -1 : 0;
}

/* a settings file as written by hand or by an older version */
static void write_cfg(const char *home, const char *fixes, const char *enhance)
{
	char p[1100];
	FILE *f;
	snprintf(p, sizeof p, "%s/%s", home, rt_game.cfg_file);
	f = fopen(p, "w");
	fprintf(f, "# test\nscale=4\nvolume=30\nfixes=%s\nenhance=%s\n", fixes, enhance);
	fclose(f);
}

/* a line of the settings file as it is on disk: its value, or 0 when there is no such line */
static const char *cfg_line(const char *home, const char *key)
{
	static char v[1100];
	char p[1100], line[1200];
	size_t n = strlen(key);
	FILE *f;
	int found = 0;
	snprintf(p, sizeof p, "%s/%s", home, rt_game.cfg_file);
	f = fopen(p, "r");
	while (f && fgets(line, sizeof line, f))
		if (!strncmp(line, key, n) && line[n] == '=') {
			snprintf(v, sizeof v, "%s", line + n + 1);
			v[strcspn(v, "\n")] = 0;
			found = 1;
		}
	if (f)
		fclose(f);
	return found ? v : 0;
}

/* the row ID of the tab T, or 0 */
static Row *find_row(int t, int id)
{
	static Row rows[MAX_ROWS];
	int i, n;
	tab = t;
	n = build_rows(rows);
	for (i = 0; i < n; i++)
		if (rows[i].id == id) {
			row = i;
			return &rows[i];
		}
	return 0;
}

static void test_sliders(const char *home)
{
	static const int stops[] = {100, 125, 150, 200, 300, 400, 600, 800};
	uint32_t m;
	Row *r;
	int i, n0;

	/* an older file, without the lines: the original's pace */
	write_cfg(home, "", "");
	CHECK(restart(home, &m) == 0 && settings.game_speed == 100 && !settings.idle_normal && !settings.wake_on_key,
		"an older file: speed %d, idle %d, wake %d", settings.game_speed, settings.idle_normal, settings.wake_on_key);

	/* the volumes step by ten, stop at the ends, and Enter goes round; the bar shows them */
	r = find_row(TAB_SOUND, R_VOLUME);
	CHECK(r && r->bar == 31 && !strcmp(r->value, "30"), "the volume's bar");
	for (i = 0; i < 12; i++)
		handle_key(0x4D00);
	CHECK(settings.volume == 100 && find_row(TAB_SOUND, R_VOLUME)->bar == 101, "volume right: %d", settings.volume);
	handle_key(0x1C0D);
	CHECK(settings.volume == 0 && find_row(TAB_SOUND, R_VOLUME)->bar == 1, "volume round: %d", settings.volume);
	handle_key(0x4B00);
	CHECK(settings.volume == 0, "volume left at 0: %d", settings.volume);
	/* a click on the bar goes there, on the rest of the row it steps */
	top = 0;
	handle_click(BAR_X + BAR_W / 2, 36 + row * 12);
	CHECK(settings.volume == 50, "a click in the middle of the bar: %d", settings.volume);
	handle_click(BAR_X + BAR_W - 1, 36 + row * 12);
	CHECK(settings.volume == 100, "a click at the bar's end: %d", settings.volume);
	handle_click(BAR_X - 2, 36 + row * 12);
	CHECK(settings.volume == 0, "a click at the bar's start: %d", settings.volume);
	handle_click(20, 36 + row * 12);
	CHECK(settings.volume == 10, "a click on the label: %d", settings.volume);

#ifndef PACE
	CHECK(!find_row(TAB_GAME, R_GAMESPEED) && !find_row(TAB_GAME, R_IDLEPACE) && !find_row(TAB_GAME, R_WAKEKEY),
		"a game without the pace settings shows their rows");
	settings_save();
	CHECK(!find_row(TAB_GAME, R_MAPLIMIT) && !cfg_line(home, "map-limit"), "nor the map animation limit's");
	CHECK(!cfg_line(home, "game-speed") && !cfg_line(home, "idle-normal") && !cfg_line(home, "wake-on-key"),
		"and writes their lines");
	(void)stops, (void)n0;
#else
	/* the speed: every stop, up, down, round, and what the next start reads */
	r = find_row(TAB_GAME, R_GAMESPEED);
	CHECK(r && r->bar == 1 && !strcmp(r->value, "100%"), "the speed's row at first");
	for (i = 0; i < 8; i++) {
		CHECK(settings.game_speed == stops[i], "stop %d is %d", i, settings.game_speed);
		CHECK(find_row(TAB_GAME, R_GAMESPEED)->bar == 1 + i * 100 / 7, "the bar at %d%%", stops[i]);
		n0 = applied;
		handle_key(0x4D00);
		CHECK(applied == n0 + 1, "the change is not applied at once");
		CHECK(restart(home, &m) == 0 && settings.game_speed == stops[i < 7 ? i + 1 : 7], "not kept: %d", settings.game_speed);
	}
	for (i = 7; i >= 0; i--) {
		CHECK(settings.game_speed == stops[i], "down, stop %d is %d", i, settings.game_speed);
		handle_key(0x4B00);
	}
	CHECK(settings.game_speed == 100, "down at 100: %d", settings.game_speed);
	handle_key(0x1C0D);
	CHECK(settings.game_speed == 125, "Enter: %d", settings.game_speed);
	settings.game_speed = 800;
	handle_key(0x1C0D);
	CHECK(settings.game_speed == 100, "Enter at the last: %d", settings.game_speed);
	top = 0;
	for (i = 0; i < 8; i++) {
		handle_click((int16_t)(BAR_X + i * BAR_W / 7), 36 + row * 12);
		CHECK(settings.game_speed == stops[i], "a click at stop %d: %d", i, settings.game_speed);
	}
	/* written by hand: between two stops, and out of range */
	settings.game_speed = 175;
	settings_save();
	CHECK(restart(home, &m) == 0 && settings.game_speed == 175, "175 by hand: %d", settings.game_speed);
	handle_key(0x4D00);
	CHECK(settings.game_speed == 200, "up from 175: %d", settings.game_speed);
	settings.game_speed = 175;
	handle_key(0x4B00);
	CHECK(settings.game_speed == 150, "down from 175: %d", settings.game_speed);
	for (i = 0; i < 3; i++) {
		static const int bad_speeds[] = {5, 9999, -3};
		settings.game_speed = bad_speeds[i];
		settings_save();
		CHECK(restart(home, &m) == 0 && settings.game_speed == (i == 1 ? 800 : 100), "%d by hand: %d", bad_speeds[i], settings.game_speed);
	}
	/* the map animation limit: Off, the default, is the first stop, and 0 in the file */
	{
		static const int limits[] = {0, 10, 15, 20, 25, 30, 40, 50, 60, 70};
		r = find_row(TAB_GAME, R_MAPLIMIT);
		CHECK(r && r->bar == 1 && !strcmp(r->value, "Off") && settings.map_limit == 0, "the limit's row at first");
		handle_key(0x4B00);
		CHECK(settings.map_limit == 0, "left of Off: %d", settings.map_limit);
		for (i = 1; i < 10; i++) {
			handle_key(i & 1 ? 0x4D00 : 0x1C0D);
			CHECK(restart(home, &m) == 0 && settings.map_limit == limits[i], "up to %d: %d", limits[i], settings.map_limit);
			CHECK(find_row(TAB_GAME, R_MAPLIMIT)->bar == 1 + i * 100 / 9, "the bar at %d", limits[i]);
		}
		CHECK(!strcmp(find_row(TAB_GAME, R_MAPLIMIT)->value, "70/s"), "its value");
		handle_key(0x4D00);
		CHECK(settings.map_limit == 70, "right of 70: %d", settings.map_limit);
		for (i = 8; i >= 0; i--) {
			handle_key(0x4B00);
			CHECK(settings.map_limit == limits[i], "down to %d: %d", limits[i], settings.map_limit);
		}
		settings.map_limit = 70;
		handle_key(0x1C0D);
		CHECK(settings.map_limit == 0, "Enter at 70: %d", settings.map_limit);
		top = 0;
		for (i = 0; i < 10; i++) {
			handle_click((int16_t)(BAR_X + i * BAR_W / 9), 36 + row * 12);
			CHECK(settings.map_limit == limits[i], "a click at stop %d: %d", i, settings.map_limit);
		}
		for (i = 0; i < 4; i++) {
			static const int hand[] = {3, 500, -1, 33}, want[] = {10, 70, 0, 33};
			settings.map_limit = hand[i];
			settings_save();
			CHECK(restart(home, &m) == 0 && settings.map_limit == want[i], "%d by hand: %d", hand[i], settings.map_limit);
		}
	}
	/* the two rows beside it */
	find_row(TAB_GAME, R_IDLEPACE);
	handle_key(0x4D00);
	CHECK(restart(home, &m) == 0 && settings.idle_normal == 1 && !settings.wake_on_key, "idle at normal pace is not kept");
	find_row(TAB_GAME, R_WAKEKEY);
	handle_key(0x1C0D);
	CHECK(restart(home, &m) == 0 && settings.idle_normal == 1 && settings.wake_on_key == 1, "wake on key is not kept");
	CHECK(cfg_line(home, "wake-on-key") && !strcmp(cfg_line(home, "wake-on-key"), "1"), "wake-on-key= in the file");
#endif
}

/* New game asks "Sure?" and starts only at a second Enter or click on it with nothing in between */
static void test_new_game(void)
{
	Row *r;
	can_new = 1;
	confirm_new = new_games = 0;
	r = find_row(TAB_GAME, R_NEWGAME);
	CHECK(r != 0, "no New game");
	handle_key(0x1C0D);
	CHECK(!new_games && confirm_new, "New game does not ask");
	handle_key(0x1C0D);
	CHECK(new_games == 1, "New game confirmed: %d", new_games);
	confirm_new = new_games = 0;
	find_row(TAB_GAME, R_NEWGAME);
	top = row >= VIS_ROWS ? row - VIS_ROWS + 1 : 0;
	{
		int16_t y = (int16_t)(36 + (row - top) * 12), other = (int16_t)(y - 24);	/* (not Keys, which opens its page) */
		handle_click(20, y);
		handle_click(20, other);
		handle_click(20, y);
		CHECK(!new_games, "New game starts at one click, after another row's");
		handle_click(20, 20);	/* a tab, and back */
		find_row(TAB_GAME, R_NEWGAME);
		handle_key(0x1C0D);
		CHECK(!new_games, "New game starts at one Enter, after another tab");
		handle_click(20, y);
		CHECK(new_games == 1, "New game confirmed by a click: %d", new_games);
	}
	can_new = confirm_new = 0;
}

/* Back to previous save: only with a backup and in the player's own game, asked twice as New game is, and
 * the row the screen opens on after a save that was cut short */
static void test_previous_save(void)
{
	Row *r;
	can_new = 1;
	CHECK(!find_row(TAB_GAME, R_BACKUP), "a row with no backup");
	half_saved = 1;
	CHECK(!overlay_show_backup(), "the screen opens with no backup to offer");
	have_backup = 1;
	can_new = 0;
	CHECK(!find_row(TAB_GAME, R_BACKUP), "a row in a replay");
	can_new = 1;
	half_saved = 0;
	r = find_row(TAB_GAME, R_BACKUP);
	CHECK(r && !strcmp(r->value, "Dec 31, 14:05") && strstr(r->help, "before your last one"), "its row");
	CHECK(!overlay_show_backup(), "the screen opens after a whole save");
	handle_key(0x1C0D);
	CHECK(!went_back && !strcmp(find_row(TAB_GAME, R_BACKUP)->value, "Sure? Enter"), "it does not ask");
	handle_key(0x4800);
	handle_key(0x5000);
	handle_key(0x1C0D);
	CHECK(!went_back, "it does not ask again after another row");
	find_row(TAB_GAME, R_NEWGAME);
	handle_key(0x1C0D);
	find_row(TAB_GAME, R_BACKUP);
	handle_key(0x1C0D);
	CHECK(!went_back && !new_games, "New game's answer is taken for this row's");
	handle_key(0x1C0D);
	CHECK(went_back == 1, "Enter twice: %d", went_back);
	half_saved = 1;
	tab = TAB_SOUND;
	row = -1;
	CHECK(overlay_show_backup() && tab == TAB_GAME, "the screen's tab after half a save");
	r = find_row(TAB_GAME, R_BACKUP);
	CHECK(r && strstr(r->help, "cut short") && strlen(r->help) <= 114, "its help after half a save");
	check_save();
	CHECK(!want_open, "the screen opens with no save that failed now");
	saves_failed = 1;
	check_save();
	CHECK(want_open, "the screen does not open after a save that failed");
	want_open = can_new = have_backup = half_saved = 0;
}

#ifdef PACE
/* a key pressed and released while the screen is open, as the platform tells of it */
static void press(uint16_t w)
{
	key_hook(w, 1);
	key_hook((uint16_t)(w & 0xFF00), 0);
	while (kq_head != kq_tail) {
		handle_key(key_queue[kq_head]);
		kq_head = (kq_head + 1) % 16;
	}
}

static int command_row(int c) { find_row(TAB_GAME, R_COMMAND0 + c); return row; }
static const char *value_of(int c) { return find_row(TAB_GAME, R_COMMAND0 + c)->value; }

/* the settings file with this keys= line, read: the number of changed keys */
static int keys_line(const char *home, const char *line)
{
	char p[1100];
	FILE *f;
	uint32_t m;
	snprintf(p, sizeof p, "%s/%s", home, rt_game.cfg_file);
	f = fopen(p, "w");
	fprintf(f, "keys=%s\n", line);
	fclose(f);
	restart(home, &m);
	return keymap_changed();
}
#endif

/* the Keys page: a key given, swapped, taken back, refused; what the game then gets; the settings file */
#ifdef PACE
/* what a key does while Look is aimed with it */
static void test_aiming_clashes(void)
{
	static const int keep[] = {27, ' ', 9, 13, '0', '1', '9', '*', '/', '+', '-', '`', '~', 'Y', 'N', 'S', 0x147, 0x148, 0x149, 0x14B, 0x14D, 0x14F, 0x150,
		0x151, 0x13B, 0x144, 0x11E, 0x126, 0x130};
	static const int confirm[] = {'A', 'K', 'Q', ',', 19, 0x10E, 0x12D, 0x14C, 0x152, 0x153, 0x158, 0x154, 0x110};
	char saved[400];
	int i, look = 0;
	keymap_save(saved, sizeof saved);
	while (rt_game.commands[look].key != 'L')
		look++;
	waits = 0;
	aimed = 'L';
	for (i = 0; i < (int)(sizeof keep / sizeof *keep); i++) {
		keymap_reset();
		keymap_give(look, keep[i]);
		CHECK(keymap_apply(keep[i]) == keep[i], "%X keeps its meaning while aiming", keep[i]);
		CHECK(keymap_apply('L') == 'L' && keymap_apply(13) == 13, "%X: the original letter and Enter confirm", keep[i]);
	}
	for (i = 0; i < (int)(sizeof confirm / sizeof *confirm); i++) {
		keymap_reset();
		keymap_give(look, confirm[i]);
		CHECK(keymap_apply(confirm[i]) == 'L', "%X does not confirm", confirm[i]);
	}
	/* Look and Attack swapped: each one's own and new key, and nothing for the other command */
	keymap_reset();
	keymap_give(look, 'A');
	CHECK(keymap_apply('a') == 'L' && keymap_apply('l') == 'l', "Look aimed, swapped with Attack");
	aimed = 'A';
	CHECK(keymap_apply('l') == 'A' && keymap_apply('a') == 'a', "Attack aimed, swapped with Look");
	aimed = 'U';
	CHECK(keymap_apply('l') == 'l' && keymap_apply('a') == 'a', "Use aimed, the two others swapped");
	aimed = 0;
	CHECK(keymap_apply('l') == 'l' && keymap_apply('a') == 'a', "nothing aimed");
	waits = 1;
	keymap_load(saved);
}
#endif

static void test_keys(const char *home)
{
#ifndef PACE
	CHECK(!find_row(TAB_GAME, R_KEYS), "a game without a list of commands has the Keys row");
	settings_save();
	CHECK(!cfg_line(home, "keys"), "and writes its line");
	CHECK(keymap_apply('a') == 'a', "and its keys are changed");
#else
	enum { ATTACK, CAST, UP, SAVE, SHOW, PASS, EXIT, LOOK };
	uint32_t m;
	Row *r;
	int i;
	open_now = 1;
	write_cfg(home, "", "");
	restart(home, &m);
	for (i = 0; i < 0x200; i++)
		CHECK(keymap_apply(i) == i, "the original keys: %X becomes %X", i, keymap_apply(i));
	r = find_row(TAB_GAME, R_KEYS);
	CHECK(r && !strcmp(r->value, "Original >") && strlen(r->help) <= 114, "the Keys row");
	press(0x1C0D);
	CHECK(keys_page && row == 2 && !strcmp(value_of(ATTACK), "A") && !strcmp(value_of(UP), "Up") && !strcmp(value_of(SAVE), "Ctrl+S")
		&& !strcmp(value_of(SHOW), "F1") && !strcmp(value_of(PASS), "Space") && !strcmp(value_of(EXIT), "Alt+X"), "the page");
	/* a free key: the old one does nothing then */
	command_row(CAST);
	press(0x1C0D);
	CHECK(capture == CAST && !strcmp(value_of(CAST), "Press a key"), "Enter does not ask for a key");
	press(0x1071);	/* q */
	CHECK(capture < 0 && !strcmp(value_of(CAST), "Q") && !strcmp(note, "Cast: Q. C does nothing now."), "Q for Cast: %s", note);
	CHECK(keymap_apply('q') == 'C' && keymap_apply('Q') == 'C' && keymap_apply('c') == 0 && keymap_apply('a') == 'a' && keymap_apply(0) == 0,
		"what the game gets");
	waits = 0;
	CHECK(keymap_apply('q') == 'q' && keymap_apply('c') == 'c', "a changed key counts outside commands");
	/* aiming: the new key confirms, for the command being aimed alone; the others stay plain */
	aimed = 'C';
	CHECK(keymap_apply('q') == 'C' && keymap_apply('Q') == 'C' && keymap_apply('c') == 'c' && keymap_apply('a') == 'a' && keymap_apply(13) == 13,
		"Cast aimed with Q");
	aimed = 'L';
	CHECK(keymap_apply('q') == 'q' && keymap_apply('l') == 'l' && keymap_apply('c') == 'c', "Look aimed: Q is Cast's");
	aimed = 0;
	waits = 1;
	CHECK(!strcmp(cfg_line(home, "keys"), "43:51"), "the settings file: %s", cfg_line(home, "keys"));
	CHECK(restart(home, &m) == 0 && keymap_apply('q') == 'C' && keymap_apply('c') == 0, "not kept at the next start");
	test_aiming_clashes();
	/* another command's key: swapped, twice */
	command_row(ATTACK);
	press(0x1C0D);
	press(0x4800);	/* up */
	CHECK(!strcmp(value_of(ATTACK), "Up") && !strcmp(value_of(UP), "A") && !strcmp(note, "Attack: Up. Walk up had that key and now has A."), "swapped: %s", note);
	CHECK(keymap_apply(0x148) == 'A' && keymap_apply('a') == 0x148, "what the game gets of the two");
	CHECK(strlen(note) <= 114, "the note is too long");
	command_row(SAVE);
	press(0x1C0D);
	press(0x4800);
	CHECK(keymap_key(SAVE) == 0x148 && keymap_key(ATTACK) == 19 && keymap_key(UP) == 'A' && keymap_changed() == 4, "swapped again");
	CHECK(restart(home, &m) == 0 && keymap_key(SAVE) == 0x148 && keymap_key(ATTACK) == 19 && keymap_key(UP) == 'A' && keymap_key(CAST) == 'Q', "all kept");
	/* refused: the port's own, a key the game cannot read; Esc: no change; the page stays */
	command_row(LOOK);
	press(0x1C0D);
	press(0x6B00);
	CHECK(capture == LOOK && note[0], "Alt+F4 is accepted");
	readable = 0;
	press(0x0200);
	CHECK(capture == LOOK, "a key the game cannot read is accepted");
	press(0x0000);
	CHECK(capture == LOOK, "Ctrl alone is accepted");
	readable = 1;
	press(0x011B);
	CHECK(capture < 0 && keymap_key(LOOK) == 'L' && open_now && keys_page, "Esc while it asks");
	/* the same key again; Enter held down; Enter itself */
	press(0x1C0D);
	press(0x266C);
	CHECK(capture < 0 && keymap_key(LOOK) == 'L' && keymap_changed() == 4, "its own key again");
	key_hook(0x1C0D, 1);
	key_hook(0x1C0D, 1);
	key_hook(0x1C0D, 1);
	press(0x1E00);
	key_hook(0x1C0D, 0);
	CHECK(capture == LOOK || keymap_key(LOOK) != 13, "Enter held down is taken for the key");
	capture = -1;
	command_row(LOOK);
	press(0x1C0D);
	press(0x1C0D);
	CHECK(keymap_key(LOOK) == 13 && keymap_apply(13) == 'L' && !strcmp(value_of(LOOK), "Enter"), "Enter as a key");
	/* Delete: the original again, and what has it gets the other */
	press(0x5300);
	CHECK(keymap_key(LOOK) == 'L' && keymap_apply('l') == 'l', "Delete");
	command_row(UP);
	r = find_row(TAB_GAME, R_COMMAND0 + UP);
	CHECK(strstr(r->help, "the original key again, Up"), "the help of a changed key: %s", r->help);
	press(0x5300);
	CHECK(keymap_key(UP) == 0x148 && keymap_key(SAVE) == 'A', "Delete with the key in use");
	/* a page of rows, the ends, and round without the tabs */
	press(0x4700);
	CHECK(row == 0, "Home");
	press(0x4800);
	CHECK(row == 13, "up from the first");
	press(0x5000);
	CHECK(row == 0, "down from the last");
	press(0x5100);
	press(0x5100);
	CHECK(row == 13, "Page Down");
	press(0x4900);
	CHECK(row == 4, "Page Up");
	/* the mouse: a row, then a click elsewhere gives up */
	top = 0;
	handle_click(20, 36 + 2 * 12);
	CHECK(capture == ATTACK, "a click on a command");
	handle_click(20, 36 + 3 * 12);
	CHECK(capture == CAST, "a click on another");
	press(0x011B);
	/* the original keys, asked twice */
	r = find_row(TAB_GAME, R_KEYSRESET);
	press(0x1C0D);
	CHECK(keymap_changed() && !strcmp(find_row(TAB_GAME, R_KEYSRESET)->value, "Sure? Enter"), "the reset does not ask");
	press(0x5000);
	press(0x4800);
	press(0x1C0D);
	CHECK(keymap_changed(), "the reset's answer is kept from before");
	press(0x1C0D);
	CHECK(!keymap_changed() && !strcmp(cfg_line(home, "keys"), ""), "the reset");
	/* back, then out */
	press(0x011B);
	CHECK(!keys_page && open_now && find_row(TAB_GAME, R_KEYS), "Esc leaves the page");
	press(0x011B);
	CHECK(!open_now, "Esc closes the screen");
	/* written by hand */
	CHECK(keys_line(home, "43:51") == 1 && keymap_key(CAST) == 'Q', "a line by hand");
	CHECK(keys_line(home, "43:41") == 0 && keymap_key(CAST) == 'C', "one key for two commands");
	CHECK(keys_line(home, "43:1B,41:157,4C:71,999:51,13:999") == 0, "keys that cannot be given, lower case, an unknown command");
	CHECK(keys_line(home, "nonsense") == 0 && keys_line(home, "43:") == 0 && keys_line(home, "43:51,") == 1, "damaged lines");
	/* every key has room */
	for (i = 1; i < 0x200; i++)
		CHECK(!keymap_name(i) || (strlen(keymap_name(i)) <= 15 && strlen(keymap_name(i)) > 0), "the name of %X", i);
	CHECK(!keymap_name(27) && !keymap_name(0x157) && !keymap_name(0x16B) && !keymap_name(0x1FF), "a key with no name");
	CHECK(!strcmp(keymap_name(0x110), "Alt+Q") && !strcmp(keymap_name(0x102), "Alt+1") && !strcmp(keymap_name(0x132), "Alt+M") &&
		!strcmp(keymap_name(0x135), "Alt+/") && !strcmp(keymap_name(0x144), "F10") && !strcmp(keymap_name(0x15E), "Ctrl+F1"), "names");
	restart(home, &m);
	keymap_reset();
	settings.keys[0] = 0;
	settings_save();
#endif
}

#ifndef _WIN32
#include <signal.h>
#include <sys/resource.h>
/* a full disk (here a limit on a file's size): the settings on disk stay as they were */
static void test_full_disk(const char *home)
{
	struct rlimit r, full;
	uint32_t m;
	settings_defaults();
	snprintf(settings.data, sizeof settings.data, "/the/game");
	settings_save();
	getrlimit(RLIMIT_FSIZE, &r);
	full = r;
	full.rlim_cur = 20;
	signal(SIGXFSZ, SIG_IGN);
	settings.volume = 90;
	setrlimit(RLIMIT_FSIZE, &full);
	settings_save();
	setrlimit(RLIMIT_FSIZE, &r);
	CHECK(restart(home, &m) == 0 && !strcmp(settings.data, "/the/game") && settings.volume == 50,
		"settings that did not fit on the disk: folder \"%s\", volume %d", settings.data, settings.volume);
}
#endif

/* the version's row: the game's text, which no key or click changes; none without one */
static void test_version(const char *home)
{
	Row *r = find_row(TAB_DISPLAY, R_VERSION);
#ifndef PACE
	CHECK(!r, "a game without a version shows its row");
	(void)home;
#else
	uint32_t m;
	int n0 = applied;
	CHECK(r && !strcmp(r->label, "Version") && !strcmp(r->value, "1.2 beta 3"), "the version's row");
	top = 0;
	handle_key(0x4D00);
	handle_key(0x4B00);
	handle_key(0x1C0D);
	handle_click(20, (int16_t)(36 + row * 12));
	CHECK(applied == n0 && find_row(TAB_DISPLAY, R_VERSION), "the version's row does something");
	CHECK(restart(home, &m) == 0 && !cfg_line(home, "version"), "the version is in the settings file");
#endif
}

int main(int argc, char **argv)
{
	const char *home = argc > 1 ? argv[1] : ".";
	uint32_t m, every = fixes_kind_mask(KIND_ANY);
	int i, kind, cuts = 0;
	char list[2048], cut[256];

	settings_defaults();
	settings_load(home);
	/* each flag turned off with all of both kinds on, then on again */
	for (i = 0; i < rt_flag_count; i++) {
		Row r = {"", "", 0, 0, R_FLAG0 + i, 0};
		save_flags(every, KIND_FIX);
		save_flags(every, KIND_ENHANCE);
		change(&r, 1);
		CHECK(restart(home, &m) == 0 && m == (every & ~(1u << i)), "%s off: %08X, not %08X", rt_flags[i].name, m, every & ~(1u << i));
		change(&r, 1);
		CHECK(restart(home, &m) == 0 && m == every, "%s on again: %08X", rt_flags[i].name, m);
		CHECK(rt_fix_count == 0 || !strcmp(settings.fixes, "all"), "all the fixes on are written \"%s\"", settings.fixes);
	}
	/* each flag alone, and none */
	for (i = 0; i < rt_flag_count; i++) {
		save_flags(1u << i, KIND_FIX);
		save_flags(1u << i, KIND_ENHANCE);
		settings_save();
		CHECK(restart(home, &m) == 0 && m == 1u << i, "%s alone: %08X", rt_flags[i].name, m);
	}
	save_flags(0, KIND_FIX);
	save_flags(0, KIND_ENHANCE);
	settings_save();
	CHECK(restart(home, &m) == 0 && m == 0, "none: %08X", m);

	/* older files: "all", a name turned off by hand, a finding's number */
	write_cfg(home, "all", "");
	CHECK(restart(home, &m) == 0 && m == fixes_kind_mask(KIND_FIX), "fixes=all: %08X", m);
	CHECK(settings.scale == 4 && settings.volume == 30, "the other settings are read");
	snprintf(list, sizeof list, "all,-%s", rt_flags[0].name);
	write_cfg(home, list, "all");
	CHECK(restart(home, &m) == 0 && m == (every & ~1u), "%s: %08X", list, m);
	/* a wrong name written by hand is still an error */
	write_cfg(home, "no-such-fix", "");
	CHECK(restart(home, &m) != 0, "an unknown name is accepted");

	/* the lists the 256-byte buffers cut: the whole names before the cut, and the game starts */
	for (kind = KIND_FIX; kind <= KIND_ENHANCE; kind++)
		for (i = 0; i < rt_flag_count; i++) {
			uint32_t want = fixes_kind_mask(kind) & ~(1u << i);
			if (!(fixes_kind_mask(kind) >> i & 1))
				continue;
			enhance_names(want, list, sizeof list);
			snprintf(cut, sizeof cut, "%s", list);
			write_cfg(home, kind == KIND_FIX ? cut : "", kind == KIND_FIX ? "" : cut);
			CHECK(restart(home, &m) == 0 && (m & ~want) == 0, "cut list without %s: %08X", rt_flags[i].name, m);
			if (strlen(list) > 255)
				cuts++;
			else
				CHECK(m == want, "a list that fits, without %s: %08X", rt_flags[i].name, m);
		}

	/* all the names at once fit in a recording's list (replay.c's and rtfixes.c's 512) */
#ifdef GAME_FIXES
	CHECK(strlen(enhance_names(every, list, sizeof list)) < 512, "a recording's list is cut");
#endif

	/* no font, or one still empty: the screen's own letters; then the game's */
	{
		static uint8_t fb[320 * 200], pal[768], game[2048];
		int k, n0 = 0, n1 = 0, same = 0;
		for (k = 0; k < 768; k++)
			pal[k] = (uint8_t)(k / 3 / 4);
		overlay_init(game);
		open_now = 1;
		tab = TAB_FIXES;
		row = 1;
		draw(fb, pal);
		for (k = 0; k < 320 * 11; k++)
			n0 += fb[k] == c_white;
		CHECK(n0 > 50, "no title with the font still empty: %d pixels", n0);
		for (k = ' ' + 1; k <= '~'; k++) {
			int j, any = 0;
			for (j = 0; j < 8; j++)
				any |= glyph_row((unsigned char)k, j);
			CHECK(any, "no letter for %c", k);
		}
		if (argc > 2) {
			FILE *f = fopen(argv[2], "wb");
			fprintf(f, "P6 320 200 255\n");
			for (k = 0; k < 320 * 200; k++)
				for (n1 = 0; n1 < 3; n1++)
					fputc(pal[fb[k] * 3 + n1] * 4, f);
			fclose(f);
		}
		memset(game + 'A' * 8, 0xAA, 8);
		for (k = 0; k < 8; k++)
			same += glyph_row('A', k) == 0xAA;
		CHECK(same == 8 && glyph_row('b', 3) == 0, "the game's font is not used once it is there");
	}

	/* Alt+Enter is kept, by the next change of another setting and by the next start */
	write_cfg(home, "", "");
	for (i = 1; i >= 0; i--) {
		Row r = {"", "", 0, 0, R_VOLUME, 0};
		restart(home, &m);
		CHECK(alt_enter != 0, "the settings do not hear of Alt+Enter");
		if (!alt_enter)
			break;
		alt_enter(i);
		CHECK(restart(home, &m) == 0 && settings.fullscreen == i, "Alt+Enter to %d is not saved", i);
		change(&r, 1);
		CHECK(settings.fullscreen == i, "a change of volume puts fullscreen back to %d", !i);
	}
	test_sliders(home);
	test_version(home);
	test_new_game();
	new_games = 0;
	test_previous_save();
	test_keys(home);
#ifndef _WIN32
	test_full_disk(home);
#endif

	printf("%s: %d fixes, %d enhancements, %d lists older versions cut; %s\n", argv[0], rt_fix_count, rt_flag_count - rt_fix_count, cuts,
		bad ? "FAILED" : "ok");
	return bad != 0;
}
