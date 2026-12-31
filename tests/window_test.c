/* The window's size against the settings (tests/run.sh, where SDL2 is installed): a window resized
 * by hand keeps its size through every change but another scale or aspect. On the display
 * SDL_VIDEODRIVER names: "dummy" (run.sh) shows nothing. */
#include "../platform/sdl2/plat_sdl2.c"

const RtGame rt_game = {.name = "test", .title = "test", .pref_dir = "test"};

static int bad;

static void is(int w, int h, const char *when)
{
	int ww, wh, i;
	for (i = 0; i < 20; i++) {	/* a window manager may take a moment */
		plat_pump();
		SDL_GetWindowSize(win, &ww, &wh);
		if (ww == w && wh == h)
			return;
		SDL_Delay(10);
	}
	bad++;
	printf("FAILED: %s: the window is %dx%d, not %dx%d\n", when, ww, wh, w, h);
}

/* what the key hook is told: the word the game would get, or a scan code and "not readable" (the
 * settings screen's Keys page takes no such key) */
static uint16_t told;
static int told_readable;
static int hear(uint16_t w, int down)
{
	if (down) {
		told = w;
		told_readable = plat_key_is_readable();
	}
	return 1;
}

static void key(SDL_Scancode sc, uint16_t mod, uint16_t want, int readable)
{
	SDL_Event e;
	memset(&e, 0, sizeof e);
	e.type = SDL_KEYDOWN;
	e.key.keysym.scancode = sc;
	e.key.keysym.sym = SDL_GetKeyFromScancode(sc);
	e.key.keysym.mod = mod;
	told = 0xFFFF;
	SDL_PushEvent(&e);
	plat_pump();
	if (told != want || told_readable != readable) {
		bad = 1;
		printf("FAILED: %s with %X: %04X, readable %d\n", SDL_GetScancodeName(sc), mod, told, told_readable);
	}
}

static void keys(void)
{
	plat_set_key_hook(hear);
	key(SDL_SCANCODE_Q, 0, 0x1071, 1);
	key(SDL_SCANCODE_Q, KMOD_LCTRL, 0x1011, 1);
	key(SDL_SCANCODE_1, KMOD_LALT, 0x0200, 1);
	key(SDL_SCANCODE_1, KMOD_LCTRL, 0x0200, 0);     /* the same word, but the game gets none */
	key(SDL_SCANCODE_F4, KMOD_LALT, 0x6B00, 1);
	key(SDL_SCANCODE_LCTRL, KMOD_LCTRL, 0, 0);
	key(SDL_SCANCODE_PAGEDOWN, 0, 0x5100, 1);
	plat_set_key_hook(0);
}

int main(void)
{
	PlatConfig c = {.scale = 2, .aspect = 1, .integer_scale = 1, .volume = 50};
	if (plat_init(&c) != 0)
		return 1;
	is(640, 480, "at the start");
	SDL_SetWindowSize(win, 700, 555);	/* as by hand */
	is(700, 555, "resized");
	c.volume = 60;
	plat_apply_config(&c);
	is(700, 555, "the volume changed");
	c.integer_scale = 0;
	plat_apply_config(&c);
	is(700, 555, "whole-number scaling changed");
	c.fullscreen = 1;
	plat_apply_config(&c);
	plat_pump();
	c.volume = 70;
	plat_apply_config(&c);
	c.fullscreen = 0;
	plat_apply_config(&c);
	is(700, 555, "fullscreen and back");
	c.scale = 3;
	plat_apply_config(&c);
	is(960, 720, "another scale");
	c.aspect = 0;
	plat_apply_config(&c);
	is(960, 600, "another aspect");
	SDL_SetWindowSize(win, 500, 400);
	is(500, 400, "resized again");
	c.fullscreen = 1;
	plat_apply_config(&c);
	c.scale = 1;
	plat_apply_config(&c);
	c.fullscreen = 0;
	plat_apply_config(&c);
	is(320, 200, "a scale chosen in fullscreen, after it");
	keys();
	plat_shutdown();
	printf("window_test: %s\n", bad ? "FAILED" : "ok");
	return bad != 0;
}
