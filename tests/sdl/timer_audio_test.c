/*
 * Module test: SDL timer and audio on AAR, with no audio thread.
 *
 * The callback writes a known ramp. The test checks that SDL_Delay keeps
 * the AAR ring fed, that the samples arrive unchanged and in order, and
 * that SDL_LockAudioDevice holds the callback off.
 */
#define _DEFAULT_SOURCE 1 /* putenv() under strict C (newlib on the Amiga) */
#include "SDL.h"
#include "SDL_aar.h"
#include "../check.h"

#include <stdlib.h>

static Sint16 next_value;
static int timer_calls;

static Uint32 count_timer(Uint32 interval, void *param)
{
    (void)param;
    ++timer_calls;
    return timer_calls < 3 ? interval : 0; /* fire three times, then stop */
}
static Uint32 callbacks;

static void ramp(void *userdata, Uint8 *stream, int len)
{
    Sint16 *out = (Sint16 *)stream;
    int frames = len / 4, i;
    (void)userdata;
    for (i = 0; i < frames; ++i) {
        out[2 * i] = next_value;
        out[2 * i + 1] = (Sint16)-next_value;
        ++next_value;
    }
    ++callbacks;
}

int aar_main(int argc, char **argv)
{
    SDL_AudioSpec want, have;
    SDL_AudioDeviceID dev;
    const aar_audio *ring;
    Uint64 t0, t1;
    Uint32 i, start, frames, before;
    int ok;

    (void)argc;
    (void)argv;
    /* As in events_test: the runner's own setting must not steer this SDL. */
    putenv((char *)"SDL_AUDIODRIVER=dummy");
    CHECK(SDL_Init(SDL_INIT_AUDIO | SDL_INIT_TIMER) == 0, "SDL_Init: %s", SDL_GetError());

    /* Timer */
    t0 = SDL_GetTicks64();
    SDL_Delay(50);
    t1 = SDL_GetTicks64();
    CHECK(t1 - t0 >= 50 && t1 - t0 < 500, "SDL_Delay(50) took %u ms", (unsigned)(t1 - t0));
    CHECK(SDL_GetPerformanceFrequency() == 1000000, "performance frequency");

    /* SDL_AddTimer runs from SDL_Delay, three times, then removes itself */
    {
        SDL_TimerID id = SDL_AddTimer(10, count_timer, NULL);
        CHECK(id != 0, "SDL_AddTimer: %s", SDL_GetError());
        SDL_Delay(100);
        CHECK(timer_calls == 3, "timer ran %d times, want 3", timer_calls);
        CHECK(!SDL_RemoveTimer(id), "timer still registered after returning 0");
    }

    /* Audio: ask for the AAR native format so the ring holds the ramp as is */
    CHECK(SDL_GetCurrentAudioDriver() && SDL_strcmp(SDL_GetCurrentAudioDriver(), "aar") == 0, "audio driver %s",
          SDL_GetCurrentAudioDriver() ? SDL_GetCurrentAudioDriver() : "(none)");
    SDL_zero(want);
    want.freq = 22050;
    want.format = AUDIO_S16LSB;
    want.channels = 2;
    want.samples = 512;
    want.callback = ramp;
    dev = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
    CHECK(dev != 0, "SDL_OpenAudioDevice: %s", SDL_GetError());
    if (!dev) {
        return CHECK_DONE("timer_audio_test");
    }
    CHECK(have.freq == 22050 && have.channels == 2 && have.format == AUDIO_S16LSB,
          "granted %d Hz, %d ch, format 0x%x", have.freq, have.channels, have.format);
    ring = AARSDL_GetAudio();
    CHECK(ring != NULL, "no AAR ring");
    if (!ring) {
        return CHECK_DONE("timer_audio_test");
    }

    /* Paused: the pump writes silence, not callback data */
    SDL_Delay(20);
    CHECK(callbacks == 0, "callback ran while paused");

    start = *ring->write_frame;
    next_value = 0;
    SDL_PauseAudioDevice(dev, 0);

    /* Locked: no callback may run, even while SDL_Delay pumps */
    SDL_LockAudioDevice(dev);
    before = callbacks;
    SDL_Delay(30);
    CHECK(callbacks == before, "callback ran while the device was locked");
    SDL_UnlockAudioDevice(dev);

    /* Running: after 300 ms the ring has been fed continuously */
    SDL_Delay(300);
    frames = *ring->write_frame - start;
    CHECK(callbacks > 0, "callback never ran");
    CHECK(frames >= 22050 * 300 / 1000, "only %u frames written in 300 ms", (unsigned)frames);

    /* The newest written samples continue the ramp without gaps. Only the
     * last ring's worth is still in the ring. */
    {
        const Uint32 mask = ring->frames - 1;
        const Uint32 end = *ring->write_frame;
        const Uint32 check = SDL_min(frames, ring->frames / 2);
        Sint16 prev = ring->samples[2 * ((end - check) & mask)];
        ok = 1;
        for (i = end - check + 1; i != end; ++i) {
            const Sint16 l = ring->samples[2 * (i & mask)];
            const Sint16 r = ring->samples[2 * (i & mask) + 1];
            if ((Sint16)(prev + 1) != l || r != (Sint16)-l) {
                ok = 0;
                printf("frame %u: %d,%d after %d\n", (unsigned)i, l, r, prev);
                break;
            }
            prev = l;
        }
        CHECK(ok, "ramp broken in the ring");
    }

    SDL_CloseAudioDevice(dev);
    CHECK(AARSDL_GetAudio() == NULL, "ring still open after close");
    SDL_Quit();
    return CHECK_DONE("timer_audio_test");
}
