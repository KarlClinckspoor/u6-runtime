/* replaces nothing: the PC speaker as samples (speaker.c), for the backends' audio callbacks. */
#ifndef RT_SPEAKER_H
#define RT_SPEAKER_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The game's thread: from ns on, the timer's channel 2 has this divisor (0 = 65536) and gate
 * (port 61h bits 0-1). Times that go back count as the last one given. */
void speaker_event(uint64_t ns, uint16_t divisor, int gate);

/* The audio thread: writes frames mono samples at rate Hz, the sound up to a little before
 * now_ns (the same clock as speaker_event's). A square wave spans -amp to amp. */
void speaker_render(int16_t *out, int frames, int rate, uint64_t now_ns, int amp);

/* Forgets everything (no other thread may be using it). */
void speaker_reset(void);

#ifdef __cplusplus
}
#endif

#endif
