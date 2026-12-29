/*
 * AAR input and lifecycle events to SDL events.
 */
#include "SDL_internal.h"

#ifdef SDL_VIDEO_DRIVER_DUMMY

#include "video/SDL_sysvideo.h"
#include "events/SDL_events_c.h"
#include "events/SDL_keyboard_c.h"
#include "events/SDL_mouse_c.h"
#include "SDL_aarvideo.h"

#include <stdlib.h>
#include "SDL_aarkeymap.h"
#include "SDL_aar.h"
#include "SDL_aartrace.h"

static Uint8 mouse_buttons; /* last AAR_MOUSE_* state, to report changes */
static SDL_bool quit_sent;  /* one SDL_QUIT per stop request */
static Uint64 quit_sent_us; /* when it was sent */

/* How long an app has to end after its SDL_QUIT before it is ended here.
 * DOSBox-X normally needs a moment; but a quit that arrives while some
 * protected-mode DOS programs run (seen with Doom under DOS4GW) leaves it
 * running the guest instead of shutting down. AAR asks an app to end
 * promptly on a stop, and the files it could still write are refused by
 * then, so nothing is lost by ending it. AARSDL_STOP_GRACE_MS overrides. */
#define AARSDL_STOP_GRACE_MS 3000u

static void send_quit(void)
{
    if (!quit_sent) {
        quit_sent = SDL_TRUE;
        quit_sent_us = aar_time_us();
        SDL_SendQuit();
    }
}

void AARSDL_CheckStopDeadline(void)
{
    Uint64 grace_us = (Uint64)AARSDL_STOP_GRACE_MS * 1000u;
    const char *env;

    if (!quit_sent) {
        return;
    }
    env = SDL_getenv("AARSDL_STOP_GRACE_MS");
    if (env && *env) {
        grace_us = (Uint64)SDL_strtoul(env, NULL, 10) * 1000u;
    }
    if (aar_time_us() - quit_sent_us >= grace_us) {
        static const char msg[] = "aarsdl: the app did not end after the stop request; ending it\n";
        aar_log(msg, (uint32_t)(sizeof msg - 1));
        exit(0);
    }
}

static void send_text(Uint32 cp)
{
    char utf8[5];
    if (cp == 0 || cp > 0xFFFF || !SDL_EventState(SDL_TEXTINPUT, SDL_QUERY)) {
        return;
    }
    if (cp < 0x80) {
        utf8[0] = (char)cp;
        utf8[1] = 0;
    } else if (cp < 0x800) {
        utf8[0] = (char)(0xC0 | (cp >> 6));
        utf8[1] = (char)(0x80 | (cp & 0x3F));
        utf8[2] = 0;
    } else {
        utf8[0] = (char)(0xE0 | (cp >> 12));
        utf8[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
        utf8[2] = (char)(0x80 | (cp & 0x3F));
        utf8[3] = 0;
    }
    SDL_SendKeyboardText(utf8);
}

static void send_mouse(SDL_Window *window, const aar_event *ev)
{
    static const struct { Uint8 aar_bit, sdl_button; } map[] = {
        { AAR_MOUSE_LEFT, SDL_BUTTON_LEFT },
        { AAR_MOUSE_RIGHT, SDL_BUTTON_RIGHT },
        { AAR_MOUSE_MIDDLE, SDL_BUTTON_MIDDLE },
    };
    const Uint8 now = (Uint8)(ev->buttons & (AAR_MOUSE_LEFT | AAR_MOUSE_RIGHT | AAR_MOUSE_MIDDLE));
    size_t i;

    if (ev->buttons & AAR_MOUSE_ABSOLUTE) {
        SDL_SendMouseMotion(window, 0, 0, ev->dx, ev->dy);
    } else if (ev->dx || ev->dy) {
        SDL_SendMouseMotion(window, 0, 1, ev->dx, ev->dy);
    }
    for (i = 0; i < SDL_arraysize(map); ++i) {
        if ((now ^ mouse_buttons) & map[i].aar_bit) {
            SDL_SendMouseButton(window, 0, (now & map[i].aar_bit) ? SDL_PRESSED : SDL_RELEASED,
                                map[i].sdl_button);
        }
    }
    mouse_buttons = now;
}

void AARSDL_DispatchEvent(const aar_event *ev)
{
    SDL_Window *window = AAR_display.window;
    AARSDL_TRACE("event: type %u code %u\n", ev->type, ev->code);

    switch (ev->type) {
    case AAR_EV_KEY_DOWN:
    case AAR_EV_KEY_UP: {
        const SDL_Scancode sc = AAR_RawkeyToScancode(ev->code);
        if (sc != SDL_SCANCODE_UNKNOWN) {
            SDL_SendKeyboardKey(ev->type == AAR_EV_KEY_DOWN ? SDL_PRESSED : SDL_RELEASED, sc);
        }
        break;
    }
    case AAR_EV_MOUSE:
        send_mouse(window, ev);
        break;
    case AAR_EV_WHEEL:
        /* AAR: +dy is towards the user. SDL: +y is away from the user. */
        SDL_SendMouseWheel(window, 0, (float)ev->dx, (float)-ev->dy, SDL_MOUSEWHEEL_NORMAL);
        break;
    case AAR_EV_TEXT:
        send_text(ev->code);
        break;
    case AAR_EV_STOP:
        send_quit();
        break;
    case AAR_EV_CLOSE_REQUEST:
        if (window) {
            SDL_SendWindowEvent(window, SDL_WINDOWEVENT_CLOSE, 0, 0);
        } else {
            SDL_SendQuit();
        }
        break;
    case AAR_EV_ACTIVE:
        if (window) {
            SDL_SetKeyboardFocus(ev->code ? window : NULL);
            SDL_SetMouseFocus(ev->code ? window : NULL);
        }
        break;
    case AAR_EV_LOW_MEMORY:
        SDL_SendAppEvent(SDL_APP_LOWMEMORY);
        break;
    default:
        break; /* joystick, menus, breaks and resizes are not used yet */
    }
}

void (*AARSDL_PumpHook)(void);

void AAR_PumpEvents(_THIS)
{
    aar_event events[32];
    uint32_t n = 0, i;

    (void)_this;
    do {
        const int rc = aar_event_poll(events, SDL_arraysize(events), &n);
        if (rc != AAR_OK) {
            AARSDL_TRACE("aar_event_poll failed: %d\n", rc);
            break;
        }
        for (i = 0; i < n; ++i) {
            AARSDL_DispatchEvent(&events[i]);
        }
    } while (n == SDL_arraysize(events));

    /* A platform may only raise the stop flag (the host runner does this for
     * --frames and signals); AAR asks apps to honour both. */
    if (aar_should_stop()) {
        send_quit();
    }
    AARSDL_CheckStopDeadline();

    /* No threads on AAR: run due timers and top up the audio ring here. */
    AARSDL_RunTimers();
    AARSDL_PumpAudio();
    AARSDL_PumpDisplay();
    if (AARSDL_PumpHook) {
        AARSDL_PumpHook();
    }
}

#endif /* SDL_VIDEO_DRIVER_DUMMY */
