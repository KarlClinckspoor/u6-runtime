/* The Worlds of Ultima layer's pace settings (tests/run.sh): wou/kbd.c's map animation limit and
 * wou/pit.c's game speed, on a clock of the test's own: sleeping
 * moves it, and a little each look at it, or a busy wait would never end. */
#include "osi.h"
#include "plat.h"
#include "../include/rtgame.h"
#include "../ui/keymap.h"
#include <stdio.h>

const RtGame rt_game = {.name = "test"};

void TimerDelay(uint32_t n);	/* pit.c */

static uint32_t clock_ms = 5000, key_at, click_at;
static int looks, bad;
#define CHECK(c, ...) do { if (!(c)) { bad++; printf("FAILED line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

uint16_t CpuSpeed = 1000;
uint32_t plat_ms(void) { return clock_ms += !(++looks % 200); }
void plat_sleep_ms(uint32_t ms) { clock_ms += ms; }
void plat_pump(void) {}
int plat_quit_requested(void) { return 0; }
int plat_key_available(void) { return key_at && clock_ms >= key_at; }
uint16_t plat_key_get(void) { key_at = 0; return 0x1E61; }
int osi_input_waits(void) { return plat_key_available() || (click_at && clock_ms >= click_at); }
void plat_log(const char *fmt, ...) { (void)fmt; }
void video_tick(void) {}
void dos_exit(int code) { (void)code; }

/* N frames of the idle map, each taking WORK ms: the time they took */
static uint32_t frames(int n, uint32_t work)
{
	uint32_t t = clock_ms;
	int i;
	while (n-- > 0) {
		CHECK(KBD_GetKey(1) == 0, "a key from nowhere");
		for (i = 0; i < 123; i++)
			osi_poll_idle(0);       /* MOUSE_SERVE's, a mouse at rest */
		clock_ms += work;
	}
	return clock_ms - t;
}

/* the settings screen's reading of a key (keymap_code) is the game's, a letter in upper case */
static void same_codes(void)
{
	unsigned w;
	for (w = 0; w < 0x10000; w++) {
		int c = osi_kbd_translate((uint16_t)w);
		CHECK(keymap_code((uint16_t)w) == (c >= 'a' && c <= 'z' ? c - 32 : c), "the key %04X", w);
	}
}

int main(void)
{
	static const int limits[] = {10, 15, 20, 25, 30, 40, 50, 60, 70};
	uint32_t t, d;
	unsigned i;

	same_codes();
	/* off: a poll waits for nothing (but osi_poll_idle's 1 ms, from the 200th on) */
	t = frames(1, 0);
	CHECK(t <= 1, "a frame without a limit took %u ms", t);
	t = frames(10, 0);
	CHECK(t >= 1100 && t <= 1300, "10 frames with a mouse at rest took %u ms", t);
	/* each limit: that many frames in a second, whatever a frame takes, if it fits */
	for (i = 0; i < sizeof limits / sizeof *limits; i++) {
		osi_set_map_limit(limits[i]);
		frames(3, 0);
		t = frames(limits[i] * 4, 5);
		CHECK(t >= 3960 && t <= 4060, "4 seconds of frames at %d a second took %u ms", limits[i], t);
	}
	/* frames slower than the limit are not slowed further */
	osi_set_map_limit(50);
	t = frames(20, 60);
	CHECK(t <= 20 * 62 + 20, "20 frames of 60 ms took %u ms", t);
	/* a key ends the wait and is that poll's; a click ends it */
	osi_set_map_limit(10);
	frames(2, 0);
	t = clock_ms;
	key_at = clock_ms + 30;
	CHECK(KBD_GetKey(1) == 'a', "the key is not the poll's that it ended");
	CHECK(clock_ms - t <= 35, "a key after 30 ms was seen after %u", clock_ms - t);
	frames(2, 0);
	t = clock_ms;
	click_at = clock_ms + 40;
	KBD_GetKey(1);
	CHECK(clock_ms - t <= 45, "a click after 40 ms was seen after %u", clock_ms - t);
	click_at = 0;
	/* the game's own waits: 100% is TimerDelay's, 2386364 a second */
	osi_set_map_limit(0);
	for (i = 100; i <= 800; i *= 2) {
		osi_set_game_speed((int)i);
		clock_ms += 100;
		t = clock_ms;
		OSI_gameDelay(2386364);
		d = clock_ms - t;
		CHECK(d >= 1000 * 100 / i - 1 && d <= 1000 * 100 / i + 2, "a second at %u%% took %u ms", i, d);
		clock_ms += 100;
		t = clock_ms;
		TimerDelay(238636);
		d = clock_ms - t;
		CHECK(d >= 99 && d <= 102, "a wait that is a sound's, at %u%%: %u ms", i, d);
	}
	/* neither touches a replay */
	osi_set_map_limit(10);
	osi_set_replay(1);
	t = clock_ms;
	for (i = 0; i < 100; i++)
		KBD_GetKey(1);
	OSI_gameDelay(2386364);
	CHECK(clock_ms - t <= 5, "a replay at full speed waited %u ms", clock_ms - t);

	printf("pace_test: %s\n", bad ? "FAILED" : "ok");
	return bad != 0;
}
