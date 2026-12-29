/*
 * Module test: AAR events become the SDL events DOSBox-X reads.
 *
 * Events are injected with AARSDL_DispatchEvent, the function the video
 * driver's pump calls for each event from aar_event_poll.
 */
#define _DEFAULT_SOURCE 1 /* putenv() under strict C (newlib on the Amiga) */
#include "SDL.h"
#include "SDL_aar.h"
#include "../check.h"

#include <stdlib.h>

static aar_event ev(uint16_t type, uint16_t code, int16_t dx, int16_t dy, uint16_t buttons)
{
    aar_event e;
    SDL_zero(e);
    e.type = type;
    e.code = code;
    e.dx = dx;
    e.dy = dy;
    e.buttons = buttons;
    return e;
}

/* Return the first event of a type the test cares about, then drain the
 * queue. SDL 2 ends every polling pass with a sentinel, so a test that
 * stopped polling early would see the next pass end before its event. */
static int interesting(const SDL_Event *e)
{
    switch (e->type) {
    case SDL_KEYDOWN: case SDL_KEYUP: case SDL_MOUSEMOTION:
    case SDL_MOUSEBUTTONDOWN: case SDL_MOUSEBUTTONUP: case SDL_MOUSEWHEEL:
    case SDL_QUIT: case SDL_TEXTINPUT:
        return 1;
    case SDL_WINDOWEVENT:
        return e->window.event == SDL_WINDOWEVENT_CLOSE;
    default:
        return 0;
    }
}

static int next(SDL_Event *out)
{
    SDL_Event e;
    int found = 0;
    while (SDL_PollEvent(&e)) {
        if (!found && interesting(&e)) {
            *out = e;
            found = 1;
        }
    }
    return found;
}

int aar_main(int argc, char **argv)
{
    SDL_Window *win;
    SDL_Event e;
    aar_event a;

    (void)argc;
    (void)argv;
    /* The host runner puts SDL_VIDEODRIVER=dummy in the process environment
     * for its own SDL (when headless). This SDL must ignore it. */
    putenv((char *)"SDL_VIDEODRIVER=dummy");
    putenv((char *)"SDL_AUDIODRIVER=dummy");
    CHECK(SDL_Init(SDL_INIT_VIDEO) == 0, "SDL_Init: %s", SDL_GetError());
    CHECK(SDL_GetCurrentVideoDriver() && SDL_strcmp(SDL_GetCurrentVideoDriver(), "aar") == 0, "video driver %s",
          SDL_GetCurrentVideoDriver() ? SDL_GetCurrentVideoDriver() : "(none)");
    win = SDL_CreateWindow("events_test", 0, 0, 320, 200, 0);
    CHECK(win && SDL_GetWindowSurface(win), "window: %s", SDL_GetError());
    while (SDL_PollEvent(&e)) {
        /* drop window setup events */
    }

    /* Key down, repeat, up: A (0x20) */
    a = ev(AAR_EV_KEY_DOWN, 0x20, 0, 0, 0);
    AARSDL_DispatchEvent(&a);
    CHECK(next(&e) && e.type == SDL_KEYDOWN && e.key.keysym.scancode == SDL_SCANCODE_A &&
              !e.key.repeat, "key A down");
    AARSDL_DispatchEvent(&a);
    CHECK(next(&e) && e.type == SDL_KEYDOWN && e.key.repeat, "key A repeat");
    a = ev(AAR_EV_KEY_UP, 0x20, 0, 0, 0);
    AARSDL_DispatchEvent(&a);
    CHECK(next(&e) && e.type == SDL_KEYUP && e.key.keysym.scancode == SDL_SCANCODE_A, "key A up");

    /* Modifier state follows the keys: Left Shift (0x60) */
    a = ev(AAR_EV_KEY_DOWN, 0x60, 0, 0, 0);
    AARSDL_DispatchEvent(&a);
    CHECK(next(&e) && (SDL_GetModState() & KMOD_LSHIFT), "shift held");
    a = ev(AAR_EV_KEY_UP, 0x60, 0, 0, 0);
    AARSDL_DispatchEvent(&a);
    CHECK(next(&e) && !(SDL_GetModState() & KMOD_LSHIFT), "shift released");

    /* A raw key with no PC equivalent produces nothing */
    a = ev(AAR_EV_KEY_DOWN, 0x7F, 0, 0, 0);
    AARSDL_DispatchEvent(&a);
    CHECK(!next(&e), "unmapped key made event type 0x%x", (unsigned)e.type);

    /* Relative mouse motion */
    CHECK(SDL_SetRelativeMouseMode(SDL_TRUE) == 0, "relative mode: %s", SDL_GetError());
    a = ev(AAR_EV_MOUSE, 0, 5, -3, 0);
    AARSDL_DispatchEvent(&a);
    CHECK(next(&e) && e.type == SDL_MOUSEMOTION && e.motion.xrel == 5 && e.motion.yrel == -3,
          "mouse motion %d,%d", (int)e.motion.xrel, (int)e.motion.yrel);

    /* Buttons: AAR right (bit 1) is SDL button 3 */
    a = ev(AAR_EV_MOUSE, 2, 0, 0, AAR_MOUSE_RIGHT);
    AARSDL_DispatchEvent(&a);
    CHECK(next(&e) && e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_RIGHT,
          "right button down");
    a = ev(AAR_EV_MOUSE, 2, 0, 0, 0);
    AARSDL_DispatchEvent(&a);
    CHECK(next(&e) && e.type == SDL_MOUSEBUTTONUP && e.button.button == SDL_BUTTON_RIGHT,
          "right button up");
    a = ev(AAR_EV_MOUSE, 3, 0, 0, AAR_MOUSE_MIDDLE);
    AARSDL_DispatchEvent(&a);
    CHECK(next(&e) && e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_MIDDLE,
          "middle button down");
    a = ev(AAR_EV_MOUSE, 3, 0, 0, 0);
    AARSDL_DispatchEvent(&a);
    CHECK(next(&e) && e.type == SDL_MOUSEBUTTONUP, "middle button up");

    /* Wheel towards the user (AAR +dy) is SDL -y */
    a = ev(AAR_EV_WHEEL, 0, 0, 1, 0);
    AARSDL_DispatchEvent(&a);
    CHECK(next(&e) && e.type == SDL_MOUSEWHEEL && e.wheel.y == -1, "wheel y %d", (int)e.wheel.y);

    /* Close gadget, then stop */
    a = ev(AAR_EV_CLOSE_REQUEST, 0, 0, 0, 0);
    AARSDL_DispatchEvent(&a);
    CHECK(next(&e) && e.type == SDL_WINDOWEVENT && e.window.event == SDL_WINDOWEVENT_CLOSE,
          "close request");
    a = ev(AAR_EV_STOP, 0, 0, 0, 0);
    AARSDL_DispatchEvent(&a);
    CHECK(next(&e) && e.type == SDL_QUIT, "stop gives SDL_QUIT");

    SDL_DestroyWindow(win);
    SDL_Quit();
    return CHECK_DONE("events_test");
}
