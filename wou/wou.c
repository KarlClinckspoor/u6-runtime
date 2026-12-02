/* The Worlds of Ultima layer's helpers (wou.h). */
#include "wou.h"
#include "rtgame.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

const char *wou_getenv(const char *suffix)
{
	char name[64];
	size_t i, n = 0;

	for (i = 0; rt_game.name[i] && n < sizeof name - 2; i++)
		name[n++] = (char)toupper((unsigned char)rt_game.name[i]);
	name[n++] = '_';
	for (i = 0; suffix[i] && n < sizeof name - 1; i++)
		name[n++] = suffix[i];
	name[n] = 0;
	return getenv(name);
}
