/* replaces nothing: the player's own keys for the game's commands (keymap.h). */
#include "keymap.h"
#include "../include/rtgame.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_COMMANDS 96
static int key_of[MAX_COMMANDS];        /* 0: its own */
static int changed;

int keymap_count(void)
{
	int n = 0;
	while (rt_game.commands && n < MAX_COMMANDS && rt_game.commands[n].name)
		n++;
	return n;
}

static int own(int i) { return rt_game.commands[i].key; }
int keymap_key(int i) { return key_of[i] ? key_of[i] : own(i); }
int keymap_changed(void) { return changed; }

static int upper(int code) { return code >= 'a' && code <= 'z' ? code - 32 : code; }

static void set(int i, int key)
{
	key_of[i] = key == own(i) ? 0 : key;
}

static void count_changed(void)
{
	int i, n = keymap_count();
	for (i = changed = 0; i < n; i++)
		changed += key_of[i] != 0;
}

static int command_with(int key)
{
	int i, n = keymap_count();
	for (i = 0; i < n; i++)
		if (keymap_key(i) == key)
			return i;
	return -1;
}

void keymap_reset(void)
{
	memset(key_of, 0, sizeof key_of);
	changed = 0;
}

void keymap_load(const char *text)
{
	int i, j, n = keymap_count();
	const char *p = text;
	keymap_reset();
	while (*p) {
		char *e;
		long o = strtol(p, &e, 16), k;
		if (e == p || *e != ':')
			break;
		p = e + 1;
		k = strtol(p, &e, 16);
		if (e == p)
			break;
		for (i = 0; i < n; i++)         /* (a command this version does not know is passed over) */
			if (own(i) == o && k > 0 && k < 0x200 && upper((int)k) == k && keymap_name((int)k))
				set(i, (int)k);
		p = *e == ',' ? e + 1 : e + strlen(e);
	}
	for (i = 0; i < n; i++)
		for (j = 0; j < i; j++)
			if (keymap_key(i) == keymap_key(j)) {
				fprintf(stderr, "%s: %s: keys= gives one key to two commands: the original keys\n", rt_game.name, rt_game.cfg_file);
				keymap_reset();
				return;
			}
	count_changed();
}

void keymap_save(char *text, size_t size)
{
	int i, n = keymap_count();
	size_t len = 0;
	text[0] = 0;
	for (i = 0; i < n; i++)
		if (key_of[i] && len + 10 < size)
			len += (size_t)snprintf(text + len, size - len, "%s%X:%X", len ? "," : "", (unsigned)own(i), (unsigned)key_of[i]);
}

int keymap_give(int i, int key)
{
	int other;
	if (!keymap_name(key) || keymap_key(i) == key)
		return -2;
	other = command_with(key);
	if (other >= 0)
		set(other, keymap_key(i));
	set(i, key);
	count_changed();
	return other;
}

int keymap_code(uint16_t w)
{
	int al = w & 0xFF, ah = w >> 8;
	if (al == 0)
		return ah ? 0x100 | ah : 0;
	if ((ah >= 0x47 && ah <= 0x51 && ah != 0x4A && ah != 0x4E) || ah == 0x0E)
		return 0x100 | ah;
	return upper(al);
}

const char *keymap_name(int key)
{
	static const struct { int key; const char *name; } named[] = {
		{' ', "Space"}, {9, "Tab"}, {13, "Enter"}, {10, "Ctrl+Enter"}, {127, "Ctrl+Backspace"}, {0x10E, "Backspace"}, {0x10F, "Shift+Tab"},
		{0x139, "Alt+Space"}, {0x147, "Home"}, {0x148, "Up"}, {0x149, "Page Up"}, {0x14B, "Left"}, {0x14C, "Keypad 5"},
		{0x14D, "Right"}, {0x14F, "End"}, {0x150, "Down"}, {0x151, "Page Down"}, {0x152, "Insert"}, {0x153, "Delete"},
		{0x158, "F12"}, {0x173, "Ctrl+Left"}, {0x174, "Ctrl+Right"}, {0x175, "Ctrl+End"}, {0x176, "Ctrl+Page Down"},
		{0x177, "Ctrl+Home"}, {0x184, "Ctrl+Page Up"}, {0x18D, "Ctrl+Up"}, {0x191, "Ctrl+Down"}, {0x192, "Ctrl+Insert"},
		{0x193, "Ctrl+Delete"}};
	static const char alt_row[] = "1234567890-=\0\0QWERTYUIOP[]\0\0ASDFGHJKL;'`\0\\ZXCVBNM,./";
	static char s[16];
	int i;
	if (key == 27 || key == 0x157 || key == 0x16B)
		return 0;
	for (i = 0; i < (int)(sizeof named / sizeof *named); i++)
		if (named[i].key == key)
			return named[i].name;
	if (key > ' ' && key < 127)
		snprintf(s, sizeof s, "%c", upper(key));
	else if (key >= 1 && key <= 26)
		snprintf(s, sizeof s, "Ctrl+%c", 'A' + key - 1);
	else if (key >= 0x102 && key < 0x102 + (int)sizeof alt_row - 1 && alt_row[key - 0x102])
		snprintf(s, sizeof s, "Alt+%c", alt_row[key - 0x102]);
	else if (key >= 0x13B && key <= 0x144)
		snprintf(s, sizeof s, "F%d", key - 0x13A);
	else if (key >= 0x154 && key <= 0x15D)
		snprintf(s, sizeof s, "Shift+F%d", key - 0x153);
	else if (key >= 0x15E && key <= 0x167)
		snprintf(s, sizeof s, "Ctrl+F%d", key - 0x15D);
	else if (key >= 0x168 && key <= 0x171)
		snprintf(s, sizeof s, "Alt+F%d", key - 0x167);
	else
		return 0;
	return s;
}

/* the keys that keep their meaning while a command asks for its target: Esc and Space cancel, Tab
 * goes to the inventory and back, Enter confirms, the directions move the aim, a digit picks a party
 * member, F1-F10 and the signs turn the status panel, Alt and a letter choose the default command.
 * Digits, Y and N also answer what Use can ask before the target question's state is gone */
static int means_something_aiming(int key)
{
	static const int alt[] = {0x11E, 0x12E, 0x114, 0x126, 0x122, 0x120, 0x132, 0x116, 0x113, 0x130};
	int i;
	for (i = 0; i < (int)(sizeof alt / sizeof *alt); i++)
		if (key == alt[i])
			return 1;
	return (key < 128 && strchr("\33 \t\r0123456789*/+-`~YN", key)) || (key >= 0x147 && key <= 0x151 && key != 0x14A && key != 0x14C && key != 0x14E) ||
		(key >= 0x13B && key <= 0x144);
}

/* the changed key of the command that asks for its target confirms the target, as the original one does */
static int apply_aiming(int code, int key)
{
	int i, o;
	if (means_something_aiming(key) || (i = command_with(key)) < 0 || !key_of[i])
		return code;
	o = rt_game.command_aimed ? rt_game.command_aimed(key) : 0;
	return o == own(i) ? o : code;
}

int keymap_apply(int code)
{
	int i, n, key = upper(code);
	if (!code || !changed)
		return code;
	if (!rt_game.command_wait || !rt_game.command_wait())
		return apply_aiming(code, key);
	i = command_with(key);
	if (i >= 0)
		return key_of[i] ? own(i) : code;
	n = keymap_count();
	for (i = 0; i < n; i++)
		if (own(i) == key)
			return 0;               /* it has another key now */
	return code;
}
