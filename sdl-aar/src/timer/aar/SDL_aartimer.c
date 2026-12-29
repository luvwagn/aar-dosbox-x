/*
 * SDL timers without threads, for AAR.
 *
 * Replaces upstream src/timer/SDL_timer.c, whose threaded timers cannot
 * start on AAR (the build excludes that file). SDL_AddTimer callbacks run
 * from the video event pump and from SDL_Delay, like SDL's Emscripten
 * timers run from the browser's event loop. A callback can be late by up
 * to one pump interval; it is never early.
 */
#include "SDL_internal.h"

#ifdef SDL_TIMER_AAR

#include "SDL_timer.h"
#include "timer/SDL_timer_c.h"
#include "SDL_aar.h"

typedef struct AAR_Timer
{
    SDL_TimerID id;
    Uint32 interval;
    Uint64 due_ms;
    SDL_TimerCallback callback;
    void *param;
    struct AAR_Timer *next;
} AAR_Timer;

static AAR_Timer *timers;
static SDL_TimerID next_id;
static SDL_bool running; /* AARSDL_RunTimers is active: no re-entry */

int SDL_TimerInit(void)
{
    return 0;
}

void SDL_TimerQuit(void)
{
    while (timers) {
        AAR_Timer *t = timers;
        timers = t->next;
        SDL_free(t);
    }
}

SDL_TimerID SDL_AddTimer(Uint32 interval, SDL_TimerCallback callback, void *param)
{
    AAR_Timer *t;

    if (!callback) {
        SDL_InvalidParamError("callback");
        return 0;
    }
    t = (AAR_Timer *)SDL_calloc(1, sizeof(*t));
    if (!t) {
        SDL_OutOfMemory();
        return 0;
    }
    t->id = ++next_id;
    t->interval = interval;
    t->due_ms = SDL_GetTicks64() + interval;
    t->callback = callback;
    t->param = param;
    t->next = timers;
    timers = t;
    return t->id;
}

SDL_bool SDL_RemoveTimer(SDL_TimerID id)
{
    AAR_Timer **link;

    for (link = &timers; *link; link = &(*link)->next) {
        if ((*link)->id == id) {
            AAR_Timer *t = *link;
            *link = t->next;
            SDL_free(t);
            return SDL_TRUE;
        }
    }
    return SDL_FALSE;
}

int AARSDL_RunTimers(void)
{
    const Uint64 now = SDL_GetTicks64();
    AAR_Timer *t;
    int fired = 0;

    if (running) {
        return 0;
    }
    running = SDL_TRUE;
restart:
    for (t = timers; t; t = t->next) {
        if (t->due_ms <= now) {
            const SDL_TimerID id = t->id;
            const Uint32 again = t->callback(t->interval, t->param);
            ++fired;
            /* The callback may have removed or added timers: look it up again. */
            for (t = timers; t && t->id != id; t = t->next) {
            }
            if (t) {
                if (again > 0) {
                    t->interval = again;
                    t->due_ms = now + again;
                } else {
                    SDL_RemoveTimer(id);
                }
            }
            goto restart;
        }
    }
    running = SDL_FALSE;
    return fired;
}

Uint32 SDL_GetTicks(void)
{
    return (Uint32)(SDL_GetTicks64() & 0xFFFFFFFF);
}

#endif /* SDL_TIMER_AAR */
