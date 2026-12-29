/*
 * SDL 2 timer for AAR: aar_time_us() for time, aar_sleep_us() for delays.
 *
 * SDL_Delay runs due timers and keeps the audio ring topped up while it
 * sleeps, because an app may sleep instead of pumping events.
 *
 * aar_sleep_us has a granule (5 ms on the ZZ9000). A shorter wait would
 * overshoot by up to that much, and DOSBox-X's SDL_Delay(1) calls would
 * each cost 5 ms, so waits shorter than the granule yield and poll the
 * clock instead.
 */
#include "SDL_internal.h"

#ifdef SDL_TIMER_AAR

#include "SDL_timer.h"
#include "SDL_aar.h"

static SDL_bool ticks_started = SDL_FALSE;
static Uint64 start_us;
Uint64 AARSDL_DelayTime;
static Uint32 sleep_granule_us; /* aar_sleep_us never sleeps less than this */

void SDL_TicksInit(void)
{
    if (ticks_started) {
        return;
    }
    ticks_started = SDL_TRUE;
    start_us = aar_time_us();
    {
        aar_info info;
        SDL_zero(info);
        if (aar_get_info(&info) == AAR_OK) {
            sleep_granule_us = info.sleep_granule_us;
        }
    }
}

void SDL_TicksQuit(void)
{
    ticks_started = SDL_FALSE;
}

Uint64 SDL_GetTicks64(void)
{
    if (!ticks_started) {
        SDL_TicksInit();
    }
    return (aar_time_us() - start_us) / 1000;
}

Uint64 SDL_GetPerformanceCounter(void)
{
    return aar_time_us();
}

Uint64 SDL_GetPerformanceFrequency(void)
{
    return 1000000;
}

void SDL_Delay(Uint32 ms)
{
    Uint64 t0, end;

    if (!ticks_started) {
        SDL_TicksInit();
    }
    t0 = aar_time_us();
    end = t0 + (Uint64)ms * 1000;

    for (;;) {
        Uint64 now;
        AARSDL_RunTimers();
        AARSDL_PumpAudio();
        AARSDL_CheckStopDeadline();
        AARSDL_PumpDisplay();
        now = aar_time_us();
        if (now >= end) {
            AARSDL_DelayTime += now - t0;
            break;
        }
        if (end - now < (Uint64)sleep_granule_us + 500u) {
            /* Too short to sleep without overshooting: give the slot up. */
            aar_yield();
            continue;
        }
        /* Sleep in slices of at most 10 ms so audio keeps flowing, and
         * leave the tail that is shorter than the granule to the yields. */
        aar_sleep_us((Uint32)SDL_min(end - now - sleep_granule_us, (Uint64)10000));
    }
}

#endif /* SDL_TIMER_AAR */
