/* The port's settings: rt_game.cfg_file in the home directory, one key=value a line. */
#ifndef PORT_SETTINGS_H
#define PORT_SETTINGS_H

#define GAME_SPEED_MIN 100
#define GAME_SPEED_MAX 800
#define MAP_LIMIT_MIN 10
#define MAP_LIMIT_MAX 70

typedef struct Settings {
	int scale;              /* 1..8 */
	int fullscreen;
	int aspect;             /* 4:3 */
	int integer_scale;
	int sound;              /* PC speaker effects */
	int volume;             /* 0..100 */
	int music;              /* the AdLib music */
	int music_volume;       /* 0..100 */
	int start_menu;         /* start with U.EXE: the main menu (and the introduction) */
	int recording;          /* black box: record every session */
	int journey;            /* log each recorded session's path and keep every recording (rt_game.journey_help) */
	int settings_at_start;  /* open the overlay before the game starts */
	/* the pace of the game's waits, for a game that has the rows (rt_game.game_speed_help ...) */
	int game_speed;         /* percent of the original's: GAME_SPEED_MIN..GAME_SPEED_MAX, 100 by default */
	int idle_normal;        /* waits for a key keep the original's pace, whatever game_speed */
	int wake_on_key;        /* a key or a click ends a wait for one, before the tick is due */
	int map_limit;          /* the idle map's frames a second at most: MAP_LIMIT_MIN..MAP_LIMIT_MAX; 0 no limit */
	char data[1024];        /* the game folder */
	/* room for every flag's name at once (32 of up to 31 characters): one turned off in the
	 * settings screen writes all the others out (tests/settings_test.c) */
	char fixes[1024];       /* the fixes of the original's faults (rtfixes.h): "" none, all, or names */
	char enhance[1024];     /* the enhancements (rtfixes.h): "" none, all, or names */
	char keys[1024];        /* the commands' keys the player changed (keymap.h): "" none */
} Settings;

extern Settings settings;

void settings_defaults(void);
/* 0 if there was no settings file yet (the first run) */
int settings_load(const char *home);
void settings_save(void);

#endif
