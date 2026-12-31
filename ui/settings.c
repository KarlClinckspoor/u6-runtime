/* replaces nothing: the port's settings file (settings.h). */
#include "settings.h"
#include "keymap.h"
#include "../include/rtgame.h"
#include "../sys/rtfixes.h"
#include "../platform/hostfs.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

Settings settings;
static char cfg_path[1100];

void settings_defaults(void)
{
	memset(&settings, 0, sizeof settings);
	settings.scale = 3;
	settings.aspect = 1;
	settings.integer_scale = 1;
	settings.sound = 1;
	settings.volume = 50;
	settings.music = 1;
	settings.music_volume = 70;
	settings.start_menu = 1;
	settings.recording = 1;
	settings.journey = 1;
	settings.settings_at_start = 0;
	settings.game_speed = 100;
	keymap_reset();
}

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

/* Until 2026-12-28 the lists held 255 characters, and a longer one was written cut short, often
 * in the middle of a name, which stopped the game at every later start. A list of just that
 * length whose last name is none of KIND's loses that name; those lost after it stay off. */
#define OLD_LIST_MAX 255
static void mend_cut_list(char *list, int kind)
{
	char *comma = strrchr(list, ','), *last = comma ? comma + 1 : list;
	const char *name;
	int i;
	if (strlen(list) != OLD_LIST_MAX)
		return;
	for (i = 0; fixes_info(i, &name, 0, 0) >= 0; i++)
		if (fixes_info(i, 0, 0, 0) == kind && !strcmp(name, last + (*last == '-')))
			return;
	fprintf(stderr, "%s: %s: the list of %s was cut short by an older version at \"%s\": check the settings screen (F11)\n",
		rt_game.name, rt_game.cfg_file, kind == KIND_FIX ? "fixes" : "enhancements", last);
	*(comma ? comma : list) = 0;
}

int settings_load(const char *home)
{
	FILE *f;
	char line[1200];
	snprintf(cfg_path, sizeof cfg_path, "%s%s%s", home,
		home[0] && home[strlen(home) - 1] != '/' && home[strlen(home) - 1] != '\\' ? "/" : "", rt_game.cfg_file);
	f = fopen(cfg_path, "r");
	if (!f)
		return 0;
	while (fgets(line, sizeof line, f)) {
		char *eq = strchr(line, '='), *v, *e;
		if (!eq || line[0] == '#')
			continue;
		*eq = 0;
		v = eq + 1;
		e = v + strlen(v);
		while (e > v && (e[-1] == '\n' || e[-1] == '\r'))
			*--e = 0;
		if (!strcmp(line, "scale")) settings.scale = clampi(atoi(v), 1, 8);
		else if (!strcmp(line, "fullscreen")) settings.fullscreen = atoi(v) != 0;
		else if (!strcmp(line, "aspect")) settings.aspect = atoi(v) != 0;
		else if (!strcmp(line, "integer")) settings.integer_scale = atoi(v) != 0;
		else if (!strcmp(line, "sound")) settings.sound = atoi(v) != 0;
		else if (!strcmp(line, "volume")) settings.volume = clampi(atoi(v), 0, 100);
		else if (!strcmp(line, "music")) settings.music = atoi(v) != 0;
		else if (!strcmp(line, "music-volume")) settings.music_volume = clampi(atoi(v), 0, 100);
		else if (!strcmp(line, "start-menu")) settings.start_menu = atoi(v) != 0;
		else if (!strcmp(line, "recording")) settings.recording = atoi(v) != 0;
		else if (!strcmp(line, "journey")) settings.journey = atoi(v) != 0;
		else if (!strcmp(line, "settings-at-start")) settings.settings_at_start = atoi(v) != 0;
		else if (!strcmp(line, "game-speed")) settings.game_speed = clampi(atoi(v), GAME_SPEED_MIN, GAME_SPEED_MAX);
		else if (!strcmp(line, "idle-normal")) settings.idle_normal = atoi(v) != 0;
		else if (!strcmp(line, "wake-on-key")) settings.wake_on_key = atoi(v) != 0;
		else if (!strcmp(line, "map-limit")) settings.map_limit = atoi(v) <= 0 ? 0 : clampi(atoi(v), MAP_LIMIT_MIN, MAP_LIMIT_MAX);
		else if (!strcmp(line, "data")) snprintf(settings.data, sizeof settings.data, "%s", v);
		else if (!strcmp(line, "fixes")) snprintf(settings.fixes, sizeof settings.fixes, "%s", v);
		else if (!strcmp(line, "keys")) snprintf(settings.keys, sizeof settings.keys, "%s", v);
		else if (!strcmp(line, "enhance")) snprintf(settings.enhance, sizeof settings.enhance, "%s", v);
	}
	fclose(f);
	mend_cut_list(settings.fixes, KIND_FIX);
	mend_cut_list(settings.enhance, KIND_ENHANCE);
	keymap_load(settings.keys);
	return 1;
}

void settings_save(void)
{
	char tmp[1110];
	FILE *f;
	int bad;
	if (!cfg_path[0])
		return;
	/* a new file first, which takes the old one's place when it is whole: a full disk or a crash
	 * would else leave the next start without the game's folder and the fixes */
	snprintf(tmp, sizeof tmp, "%s.new", cfg_path);
	f = fopen(tmp, "w");
	if (!f)
		return;
	fprintf(f, "# %s\n", rt_game.cfg_heading);
	fprintf(f, "scale=%d\nfullscreen=%d\naspect=%d\ninteger=%d\nsound=%d\nvolume=%d\nmusic=%d\n"
		"music-volume=%d\nstart-menu=%d\nrecording=%d\nsettings-at-start=%d\ndata=%s\n",
		settings.scale, settings.fullscreen, settings.aspect, settings.integer_scale, settings.sound,
		settings.volume, settings.music, settings.music_volume, settings.start_menu, settings.recording,
		settings.settings_at_start, settings.data);
	if (rt_game.journey_help)
		fprintf(f, "journey=%d\n", settings.journey);
	if (rt_game.game_speed_help)
		fprintf(f, "game-speed=%d\n", settings.game_speed);
	if (rt_game.idle_pace_help)
		fprintf(f, "idle-normal=%d\n", settings.idle_normal);
	if (rt_game.wake_key_help)
		fprintf(f, "wake-on-key=%d\n", settings.wake_on_key);
	if (rt_game.map_limit_help)
		fprintf(f, "map-limit=%d\n", settings.map_limit);
	if (rt_game.commands)
		fprintf(f, "keys=%s\n", settings.keys);
	/* fixes= (port/sys/fixes.h, docs/port/FIXES.md): none unless the player writes it */
	fprintf(f, "fixes=%s\nenhance=%s\n", settings.fixes, settings.enhance);
	bad = ferror(f);
	if (fclose(f) != 0 || bad || hostfs_replace(tmp, cfg_path) != 0) {
		fprintf(stderr, "%s: cannot write %s\n", rt_game.name, cfg_path);
		remove(tmp);
	}
}
