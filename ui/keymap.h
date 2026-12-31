/* The player's own keys for the game's commands (F11, the Game tab's Keys row).
 *
 * A game lists its commands in rt_game.commands, each with the key code its own code looks for:
 * what KBD_GetKey gives (wou/kbd.c), a letter in upper case. The player gives a command another key;
 * keymap_apply then turns that key into the command's own code before the game, and the recording,
 * see it. So the game's code is untouched, a recording holds the original keys, and any build
 * replays it.
 *
 * It does so only while rt_game.command_wait() says that the game waits for a command: names,
 * conversations, yes/no questions and menus keep the plain keys. So does aiming, but for one key: the
 * new key of the command being aimed (rt_game.command_aimed) becomes its own, which confirms the
 * target, unless it has another meaning there. */
#ifndef KEYMAP_H
#define KEYMAP_H

#include <stddef.h>
#include <stdint.h>

/* the settings' keys= line: "ORIGINAL:NEW,..." in hexadecimal, the changed commands only. A line
 * that gives two commands one key is not used at all. */
void keymap_load(const char *text);
void keymap_save(char *text, size_t size);

int keymap_count(void);                 /* the game's commands */
int keymap_changed(void);               /* how many have another key than their own */
int keymap_key(int command);            /* the key code it has now */
/* KEY becomes COMMAND's. Another command that has it gets COMMAND's old key: its number, else -1;
 * -2: KEY cannot be given (keymap_name gives 0 for it, or it is COMMAND's already) */
int keymap_give(int command, int key);
void keymap_reset(void);                /* all the original keys */

/* a BIOS word's key code, as KBD_GetKey makes it, a letter in upper case */
int keymap_code(uint16_t bios_key);
/* "Ctrl+S", "Page Up", "F5"; 0 for a key no command can have: none the game can read, the port's own
 * (F11, Alt+Enter, Alt+F4), and Esc, which leaves the choice of a key */
const char *keymap_name(int key);

/* what KBD_GetKey gives the game for CODE: 0 for a key that was taken from its command */
int keymap_apply(int code);

#endif
