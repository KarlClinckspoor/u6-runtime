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
	plat_shutdown();
	printf("window_test: %s\n", bad ? "FAILED" : "ok");
	return bad != 0;
}
