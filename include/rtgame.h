/* What the runtime asks of the game it runs: its names, and the texts the runtime shows that
 * name it. Each game defines one `rt_game` (Ultima VI: port/game/rtgame.c). */
#ifndef RT_GAME_H
#define RT_GAME_H

typedef struct RtGame {
	const char *name;            /* the program's short name: log prefix ("u6: ..."), argv[0] fallback */
	const char *title;           /* the window's and the message boxes' title */
	const char *pref_dir;        /* the home folder's name under the user's data folder (SDL_GetPrefPath) */
	const char *cfg_file;        /* the settings file in the home folder */
	const char *cfg_heading;     /* the settings file's first line, after "# " */
	const char *env_debug;       /* the environment variable that turns on the runtime's debug logs */
	const char *settings_title;  /* the settings screen's title bar */
	const char *folder_help;     /* the settings screen: help of the Game folder row */
	const char *start_menu_help; /* the settings screen: help of the Main menu at start row */
	const char *fixes_doc;       /* where the fixes and enhancements are described (--fixes list) */
} RtGame;

extern const RtGame rt_game;

#endif
