/* The fixes and the enhancements (rtfixes.h), over the game's table rt_flags. */
#include "rtfixes.h"
#include "../include/rtgame.h"
#include <stdlib.h>
#include <string.h>

uint32_t enhance_on;

static int kind_of(int i)
{
	return i < rt_fix_count ? KIND_FIX : KIND_ENHANCE;
}

static uint32_t kind_mask(int kind)
{
	uint32_t m = 0;
	int i;
	for (i = 0; i < rt_flag_count; i++)
		if (kind == KIND_ANY || kind_of(i) == kind)
			m |= 1u << i;
	return m;
}

uint32_t fixes_kind_mask(int kind) { return kind_mask(kind); }

int fixes_info(int i, const char **name, const char **cr, const char **about)
{
	if (i < 0 || i >= rt_flag_count)
		return -1;
	if (name) *name = rt_flags[i].name;
	if (cr) *cr = rt_flags[i].cr;
	if (about) *about = rt_flags[i].about;
	return kind_of(i);
}

static int index_of(const char *name, size_t n, int kind)
{
	int i;
	for (i = 0; i < rt_flag_count; i++)
		if ((kind == KIND_ANY || kind_of(i) == kind) && strlen(rt_flags[i].name) == n && !strncmp(rt_flags[i].name, name, n))
			return i;
	for (i = 0; i < rt_fix_count; i++)     /* or a fix's finding: cr-004, CR-004 */
		if (kind != KIND_ENHANCE && n == 6 && !strncmp(rt_flags[i].cr + 3, name + 3, 3) &&
		    (name[0] | 32) == 'c' && (name[1] | 32) == 'r' && name[2] == '-')
			return i;
	return -1;
}

int fixes_parse(const char *list, uint32_t *mask, int kind)
{
	uint32_t m = *mask, all = kind_mask(kind);
	const char *p = list;
	while (p && *p) {
		const char *e = strchr(p, ',');
		size_t n = e ? (size_t)(e - p) : strlen(p);
		int off = 0, i;
		while (n && *p == ' ')
			p++, n--;
		while (n && p[n - 1] == ' ')
			n--;
		if (n && *p == '-')
			off = 1, p++, n--;
		if ((n == 3 && !strncmp(p, "all", 3)) || (n == 1 && *p == '1'))
			m = off ? m & ~all : m | all;
		else if ((n == 4 && !strncmp(p, "none", 4)) || (n == 1 && *p == '0'))
			m &= ~all;
		else if (n) {
			if ((i = index_of(p, n, kind)) < 0) {
				fprintf(stderr, "%s: no %s %.*s (%s list)\n", rt_game.name, kind == KIND_ENHANCE ? "enhancement" : "fix",
					(int)n, p, kind == KIND_ENHANCE ? "--enhance" : "--fixes");
				return -1;
			}
			m = off ? m & ~(1u << i) : m | (1u << i);
		}
		p = e ? e + 1 : 0;
	}
	*mask = m;
	return 0;
}

char *enhance_names(uint32_t mask, char *buf, int n)
{
	int i, k = 0;
	if (n > 0)
		buf[0] = 0;
	for (i = 0; i < rt_flag_count; i++)
		if ((mask >> i) & 1u && k < n)
			k += snprintf(buf + k, (size_t)(n - k), "%s%s", k ? "," : "", rt_flags[i].name);
	return buf;
}

void fixes_list(FILE *f, int kind)
{
	int i;
	if (kind == KIND_ENHANCE)
		fprintf(f, "Enhancements, changes to what the original does by design, all off unless turned on\n"
			"(--enhance all or names, or enhance= in %s; %s):\n\n", rt_game.cfg_file, rt_game.fixes_doc);
	else
		fprintf(f, "Fixes of the original game's faults, all off unless turned on (--fixes all, or\n"
			"fixes=all in %s); off, the port plays exactly as DOS (%s):\n\n", rt_game.cfg_file, rt_game.fixes_doc);
	for (i = 0; i < rt_flag_count; i++)
		if (kind_of(i) == kind)
			fprintf(f, "  %-18s %-6s  %s\n", rt_flags[i].name, rt_flags[i].cr, rt_flags[i].about);
}

int fixes_from_recording(const char *path, uint32_t *mask)
{
	unsigned char h[15];
	char names[512];
	unsigned len;
	FILE *f = fopen(path, "rb");
	*mask = 0;
	if (!f)
		return 0;                   /* the replay itself says it cannot open it */
	if (fread(h, 1, 12, f) != 12 || (h[4] != 5 && h[4] != 6)) {
		fclose(f);
		return 0;                   /* format 4: DOS's, or the port's without fixes */
	}
	if (fread(h + 12, 1, 3, f) != 3 || h[12] != 9 || (len = h[13] | (unsigned)h[14] << 8) >= sizeof names
	    || fread(names, 1, len, f) != len) {
		fclose(f);
		fprintf(stderr, "%s: %s is a format %d recording without its fixes\n", rt_game.name, path, h[4]);
		return -1;
	}
	fclose(f);
	names[len] = 0;
	if (fixes_parse(names, mask, KIND_ANY) < 0) {
		fprintf(stderr, "%s: %s was recorded with a fix or enhancement this build does not have (%s)\n", rt_game.name, path, names);
		return -1;
	}
	return 0;
}

void fixes_log(void)
{
	char b[512];
	uint32_t fixes = enhance_on & kind_mask(KIND_FIX), enh = enhance_on & kind_mask(KIND_ENHANCE);
	if (fixes)
		fprintf(stderr, "%s: fixes: %s (not as DOS: gameplay changed)\n", rt_game.name, enhance_names(fixes, b, sizeof b));
	if (enh)
		fprintf(stderr, "%s: enhancements: %s (not as DOS)\n", rt_game.name, enhance_names(enh, b, sizeof b));
}
