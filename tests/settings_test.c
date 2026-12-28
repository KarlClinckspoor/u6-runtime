/* The settings screen's Fixes and Enhance tabs against the settings file (tests/run.sh): with all
 * of a kind on, each one turned off in turn by the screen's own code is saved, read back as the
 * next start reads it, and must be all but that one. Also the lists older versions wrote, the ones
 * they cut short included, and the screen's own letters.
 *
 *   settings_test HOME [FB]     HOME: a scratch folder; FB: the screen drawn with no game font is
 *                               written there, 320x200 as a .ppm
 * Built with a game's fixes table (-DGAME_FIXES), or else with 32 flags of the longest names. */
#include "../ui/overlay.c"
#include <stdlib.h>

const RtGame rt_game = {.name = "test", .cfg_file = "test.cfg", .cfg_heading = "test", .settings_title = "Settings (test)",
	.folder_help = "The game's folder.", .start_menu_help = "Starts with the menu.", .fixes_doc = "FIXES.md",
	.journey_help = "Logs the journey."};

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
void session_apply_settings(void) {}
int session_can_start_new_game(void) { return 0; }
void session_new_game(void) {}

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
		Row r = {"", "", 0, 0, R_FLAG0 + i};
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
		Row r = {"", "", 0, 0, R_VOLUME};
		restart(home, &m);
		CHECK(alt_enter != 0, "the settings do not hear of Alt+Enter");
		if (!alt_enter)
			break;
		alt_enter(i);
		CHECK(restart(home, &m) == 0 && settings.fullscreen == i, "Alt+Enter to %d is not saved", i);
		change(&r, 1);
		CHECK(settings.fullscreen == i, "a change of volume puts fullscreen back to %d", !i);
	}
	printf("%s: %d fixes, %d enhancements, %d lists older versions cut; %s\n", argv[0], rt_fix_count, rt_flag_count - rt_fix_count, cuts,
		bad ? "FAILED" : "ok");
	return bad != 0;
}
