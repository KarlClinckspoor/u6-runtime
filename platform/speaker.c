/* replaces nothing: the PC speaker as samples.
 *
 * The games make their effects by reprogramming the timer's channel 2 and its gate every
 * 50 us to 1 ms, far more often than an audio callback runs (every 46 ms). So each change is
 * queued with its time, and the callback plays the queue back one buffer late, when every
 * change of the stretch it renders is known.
 *
 * The timer (8253, mode 3, as the BIOS leaves it):
 *   - its output is high for half the count, then low for the other half;
 *   - a count written while it runs takes effect at the next half period: a noise that writes
 *     a new count every 82 us does not restart the wave each time;
 *   - with the gate off it stops; the gate's rising edge starts it again, high, with the
 *     latest count. The speaker is low while the gate is off.
 * Each sample is the mean of the speaker's level over its duration, which is what keeps edges
 * between two samples, and pulses shorter than one. A tone above hearing (the 19.9 kHz carrier
 * of the pulse waves) is its mean level: half. A high-pass filter then removes the constant
 * part, as the speaker does. */
#include "speaker.h"

#include <string.h>

#define PIT_HZ 1193182.0
#define CARRIER_DIV 64		/* divisors below this (18.6 kHz and up) are a constant level */
#define MARGIN_NS 5000000	/* the game may give a change's time this late */
#define HIGHPASS_HZ 40.0

/* one writer (the game's thread), one reader (the audio thread) */
#define QUEUE 16384		/* a power of 2; the fastest effects make 18000 changes a second */
struct event {
	uint64_t ns;
	uint16_t divisor;
	uint16_t gate;
};
static struct event queue[QUEUE];
static uint32_t q_head;		/* next to read */
static uint32_t q_tail;		/* next to write */
static uint32_t lost;		/* the queue was full: 1 << 31 | gate << 16 | divisor, the state since */
static uint64_t last_ns;	/* the writer's */

/* the reader's: the timer */
static int started;
static int64_t cursor;		/* the time rendered so far */
static int gate, high;
static uint16_t divisor;
static double half_left;	/* ns to the output's next change */
static double hp_in, hp_out;

void speaker_reset(void)
{
	q_head = q_tail = lost = 0;
	last_ns = 0;
	started = gate = high = 0;
	divisor = 0;
	cursor = 0;
	half_left = hp_in = hp_out = 0;
}

void speaker_event(uint64_t ns, uint16_t div, int on)
{
	uint32_t tail = q_tail;

	if (ns < last_ns)
		ns = last_ns;
	last_ns = ns;
	if (tail - __atomic_load_n(&q_head, __ATOMIC_ACQUIRE) >= QUEUE) {
		__atomic_store_n(&lost, 0x80000000u | (uint32_t)(on != 0) << 16 | div, __ATOMIC_RELEASE);
		return;
	}
	/* what was lost is older than this one */
	__atomic_store_n(&lost, 0, __ATOMIC_RELEASE);
	queue[tail % QUEUE].ns = ns;
	queue[tail % QUEUE].divisor = div;
	queue[tail % QUEUE].gate = (uint16_t)(on != 0);
	__atomic_store_n(&q_tail, tail + 1, __ATOMIC_RELEASE);
}

static double half_ns(void)
{
	return (divisor ? divisor : 65536) * (0.5e9 / PIT_HZ);
}

static void set_state(uint16_t div, int on)
{
	divisor = div;
	if (on && !gate) {
		high = 1;
		half_left = half_ns();
	}
	gate = on;
}

/* the level (0..1) times ns, over the next ns */
static double run(double ns)
{
	double sum = 0;

	if (!gate)
		return 0;
	while (ns > 0) {
		double d = half_left < ns ? half_left : ns;
		int carrier = divisor && divisor < CARRIER_DIV;
		sum += carrier ? d * 0.5 : high ? d : 0;
		ns -= d;
		half_left -= d;
		if (half_left <= 0) {
			high = !high;
			half_left = half_ns();
		}
	}
	return sum;
}

void speaker_render(int16_t *out, int frames, int rate, uint64_t now_ns, int amp)
{
	double sample_ns = 1e9 / rate, pos = 0, k = 1.0 - 6.283185307 * HIGHPASS_HZ / rate;
	int64_t len = (int64_t)(frames * sample_ns), latest = (int64_t)now_ns - MARGIN_NS;
	uint32_t head = q_head, tail = __atomic_load_n(&q_tail, __ATOMIC_ACQUIRE);
	int64_t late = latest - (cursor + len);
	int i;

	/* Keep to the game's clock. Too early: wait (the state holds), the changes are not all
	 * known yet. Too late (the audio clock is slower, or it stopped for a while): skip, in a
	 * silence if there is one soon. In between, callbacks may come unevenly. */
	if (!started || late < 0 || (late > len + len / 2 + 20000000 && head == tail && !gate) ||
	    late > 4 * len + 250000000) {
		started = 1;
		cursor = latest - len;
	}
	for (i = 0; i < frames; i++) {
		double end = (i + 1) * sample_ns, sum = 0, level, v;

		while (head != tail) {
			const struct event *e = &queue[head % QUEUE];
			double at = (double)((int64_t)e->ns - cursor);
			if (at >= end)
				break;
			if (at > pos) {
				sum += run(at - pos);
				pos = at;
			}
			set_state(e->divisor, e->gate);
			head++;
		}
		sum += run(end - pos);
		pos = end;
		level = sum / sample_ns * 2 * amp;
		hp_out = k * (hp_out + level - hp_in);
		hp_in = level;
		v = hp_out;
		out[i] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
	}
	cursor += len;
	__atomic_store_n(&q_head, head, __ATOMIC_RELEASE);
	if (head == tail) {
		uint32_t s = __atomic_exchange_n(&lost, 0, __ATOMIC_ACQ_REL);
		if (s)
			set_state((uint16_t)s, (int)(s >> 16 & 1));
	}
}
