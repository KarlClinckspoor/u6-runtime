/* Opens Ultima Cartographer (https://karlclinckspoor.github.io/UltimaCartographer/), the maps of the
 * Ultimas, on a game's map, with a Hero's journey log when there is one: the settings screen's
 * "Open in Cartographer" (rt_game.open_map, which each game writes with this).
 *
 * The site is on the web and the log on this computer, where a web page cannot read it. So the
 * port writes PAGE, a small page of its own that holds the log, and opens that in the browser. It
 * packs the log (gzip, base64url) and goes on to the site with it after the address's #, a part
 * that browsers do not send to the server: the log stays on this computer. The site's side is its
 * docs/journey.md, "A log in a link".
 *
 * The random generator's state, the last value of an entry, goes as 0: the map has no use for it,
 * and it is half of what the log packs to. */
#include "cartographer.h"
#include "../platform/plat.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#endif

#define SITE "https://karlclinckspoor.github.io/UltimaCartographer/"

static const char page_top[] =
	"<!DOCTYPE html>\n<html lang=\"en\"><head><meta charset=\"utf-8\"><title>Ultima Cartographer</title></head>\n"
	"<body style=\"font:1rem sans-serif;margin:3rem\">\n<p id=\"say\">Opening Ultima Cartographer...</p>\n"
	"<script type=\"text/plain\" id=\"log\">";

/* 1,000,000: Firefox takes addresses of 1 MB, Chromium of 2 */
static const char page_end[] =
	"(async () => {\n"
	"  const log = document.getElementById('log').textContent.trim().replace(/,\\d+\\]$/gm, ',0]');\n"
	"  let to = map, packed = '';\n"
	"  if (log) try {\n"
	"    const zip = new Blob([log]).stream().pipeThrough(new CompressionStream('gzip'));\n"
	"    for (const b of new Uint8Array(await new Response(zip).arrayBuffer())) packed += String.fromCharCode(b);\n"
	"    packed = btoa(packed).replace(/\\+/g, '-').replace(/\\//g, '_').replace(/=/g, '');\n"
	"    if (packed.length < 1000000) to = map + '?journey=' + packed;\n"
	"  } catch (e) { console.error(e); }\n"
	"  if (log && to === map) document.getElementById('say').innerHTML =\n"
	"    'This journey could not be sent along. <a href=\"' + map + '\">Open Ultima Cartographer</a> and choose the log there: it is journey.jsonl, in the newest folder of recordings beside this page.';\n"
	"  else location.replace(to);\n"
	"})();\n</script></body></html>\n";

/* PATH as a file:// address */
static void file_url(char *out, size_t size, const char *path)
{
	size_t n = (size_t)snprintf(out, size, "file://%s", path[0] == '/' ? "" : "/");
	for (; *path && n + 4 < size; path++) {
		unsigned char c = (unsigned char)*path;
		if (c == '\\')
			c = '/';
		if ((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || strchr("/:-_.~", c))
			out[n++] = (char)c;
		else
			n += (size_t)snprintf(out + n, size - n, "%%%02X", c);
	}
	out[n] = 0;
}

int cartographer_open(const char *game, const char *log, const char *page)
{
	char url[4096], *full;
	FILE *in, *out = fopen(page, "wb");
	int c, bad;
	if (!out)
		return -1;
	fputs(page_top, out);
	if (log && (in = fopen(log, "rb")) != 0) {
		while ((c = getc(in)) != EOF) {
			if (c == '<')
				fputs("\\u003c", out);	/* the same in JSON; no </script> in the page */
			else
				putc(c, out);
		}
		fclose(in);
	}
	fprintf(out, "</script>\n<script>\nconst map = '%s#%s';\n", SITE, game);
	fputs(page_end, out);
	bad = ferror(out);
	if (fclose(out) != 0 || bad)
		return -1;
	/* the home folder may be a relative path (--home) */
#ifdef _WIN32
	full = _fullpath(0, page, 0);
#else
	full = realpath(page, 0);
#endif
	if (!full)
		return -1;
#ifdef _WIN32
	{	/* the browser reads the address as UTF-8, the path is in Windows' code page */
		WCHAR w[1200];
		char u[3600];
		if (MultiByteToWideChar(CP_ACP, 0, full, -1, w, 1200) && WideCharToMultiByte(CP_UTF8, 0, w, -1, u, sizeof u, NULL, NULL)) {
			free(full);
			full = _strdup(u);
			if (!full)
				return -1;
		}
	}
#endif
	file_url(url, sizeof url, full);
	free(full);
	return plat_open_url(url);
}
