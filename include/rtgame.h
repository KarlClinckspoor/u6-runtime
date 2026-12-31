/* What the runtime asks of the game it runs: its names, and the texts the runtime shows that
 * name it. Each game defines one `rt_game` (Ultima VI: port/game/rtgame.c). */
#ifndef RT_GAME_H
#define RT_GAME_H

typedef struct RtCommand {
	const char *name;            /* on the settings screen: 22 characters at most */
	int key;                     /* the original's, as KBD_GetKey gives it; a letter in upper case */
} RtCommand;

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
	const char *journey_help;    /* the settings screen: help of the Hero's journey row; 0: the game keeps
	                              * no such log, and there is no row and no journey= in the settings file */
	const char *recording_help;  /* the settings screen: help of the Record sessions row; 0: the usual text */
	int (*open_map)(void);       /* the settings screen's "Open in Cartographer" row (Game tab): opens the
	                              * game's maps in the browser with the Hero's journey (ui/cartographer.h);
	                              * 0, or -1 when it could not. 0 here: no such row */
	/* the pace of the game's waits (Game tab), for a game whose clock obeys them: each is its row's
	 * help, or 0: no such row and no such line in the settings file. session_apply_settings, called
	 * at every change, gives the settings to the clock */
	const char *game_speed_help; /* the Game speed slider: settings.game_speed, game-speed= */
	const char *idle_pace_help;  /* Idle at normal pace: settings.idle_normal, idle-normal= */
	const char *wake_key_help;   /* Wake on key: settings.wake_on_key, wake-on-key= */
	const char *map_limit_help;  /* the Map animation limit slider: settings.map_limit, map-limit= */
	const char *version;         /* the port's version, as the settings screen's Version row (Display tab)
	                              * shows it, at most 15 characters; 0: no such row */
	/* the backup of the saved game (sys/savekeep.h): what a whole SAVEGAME\\OBJLIST looks like. 0:
	 * the game keeps none, and the settings screen has no such row */
	int save_size;               /* its size at least */
	int save_mark;               /* the byte of it that is not 0 once there is a character */
	/* the commands the player can give other keys (ui/keymap.h), ended by a name of 0; 0: the
	 * settings screen has no Keys row */
	const RtCommand *commands;
	int (*command_wait)(void);   /* 1 while the game waits for one of them: not for text, an answer or a target */
	/* while the game asks for a command's target: the command's own key, which confirms the target
	 * there; else 0, and 0 if KEY has a meaning of its own at the question (what is common to the
	 * games, as the directions, need not be told: ui/keymap.c) */
	int (*command_aimed)(int key);
} RtGame;

extern const RtGame rt_game;

#endif
