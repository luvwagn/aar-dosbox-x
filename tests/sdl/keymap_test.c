/*
 * Module test: Amiga raw key to SDL scancode table. Needs no display.
 */
#include "SDL.h"
#include "SDL_aar.h"
#include "../check.h"

int aar_main(int argc, char **argv)
{
    static const struct { unsigned raw; SDL_Scancode sc; } fixed[] = {
        { 0x10, SDL_SCANCODE_Q }, { 0x20, SDL_SCANCODE_A }, { 0x31, SDL_SCANCODE_Z },
        { 0x01, SDL_SCANCODE_1 }, { 0x0A, SDL_SCANCODE_0 }, { 0x40, SDL_SCANCODE_SPACE },
        { 0x44, SDL_SCANCODE_RETURN }, { 0x43, SDL_SCANCODE_KP_ENTER }, { 0x45, SDL_SCANCODE_ESCAPE },
        { 0x41, SDL_SCANCODE_BACKSPACE }, { 0x46, SDL_SCANCODE_DELETE }, { 0x42, SDL_SCANCODE_TAB },
        { 0x4C, SDL_SCANCODE_UP }, { 0x4D, SDL_SCANCODE_DOWN }, { 0x4E, SDL_SCANCODE_RIGHT },
        { 0x4F, SDL_SCANCODE_LEFT }, { 0x50, SDL_SCANCODE_F1 }, { 0x59, SDL_SCANCODE_F10 },
        { 0x60, SDL_SCANCODE_LSHIFT }, { 0x61, SDL_SCANCODE_RSHIFT }, { 0x63, SDL_SCANCODE_LCTRL },
        { 0x64, SDL_SCANCODE_LALT }, { 0x65, SDL_SCANCODE_RALT }, { 0x62, SDL_SCANCODE_CAPSLOCK },
        { 0x0F, SDL_SCANCODE_KP_0 }, { 0x3F, SDL_SCANCODE_KP_9 }, { 0x3C, SDL_SCANCODE_KP_PERIOD },
    };
    /* Keys every PC program expects: each must be reachable from some raw key. */
    static const SDL_Scancode needed[] = {
        SDL_SCANCODE_F11, SDL_SCANCODE_F12, SDL_SCANCODE_INSERT, SDL_SCANCODE_HOME,
        SDL_SCANCODE_END, SDL_SCANCODE_PAGEUP, SDL_SCANCODE_PAGEDOWN,
        SDL_SCANCODE_NUMLOCKCLEAR, SDL_SCANCODE_KP_MINUS, SDL_SCANCODE_KP_PLUS,
        SDL_SCANCODE_KP_MULTIPLY, SDL_SCANCODE_KP_DIVIDE, SDL_SCANCODE_GRAVE,
        SDL_SCANCODE_BACKSLASH, SDL_SCANCODE_NONUSBACKSLASH,
    };
    int seen[SDL_NUM_SCANCODES] = { 0 };
    unsigned raw;
    size_t i;
    int letters = 0;

    (void)argc;
    (void)argv;

    for (i = 0; i < SDL_arraysize(fixed); ++i) {
        CHECK(AAR_RawkeyToScancode(fixed[i].raw) == fixed[i].sc,
              "raw 0x%02X gives %d, want %d", fixed[i].raw,
              (int)AAR_RawkeyToScancode(fixed[i].raw), (int)fixed[i].sc);
    }

    for (raw = 0; raw < 0x80; ++raw) {
        const SDL_Scancode sc = AAR_RawkeyToScancode(raw);
        if (sc == SDL_SCANCODE_UNKNOWN) {
            continue;
        }
        if (sc <= 0 || sc >= SDL_NUM_SCANCODES) {
            CHECK(0, "raw 0x%02X out of range", raw);
            continue;
        }
        /* One scancode per key, except Help, which doubles as F12 for
         * keyboards without one (0x5F and 0x6F). */
        if (seen[sc] && !(sc == SDL_SCANCODE_F12)) {
            CHECK(0, "scancode %d mapped twice (raw 0x%02X and earlier)", (int)sc, raw);
        }
        seen[sc] = 1;
        if (sc >= SDL_SCANCODE_A && sc <= SDL_SCANCODE_Z) {
            ++letters;
        }
    }
    CHECK(letters == 26, "%d letters mapped, want 26", letters);
    for (i = 0; i < SDL_arraysize(needed); ++i) {
        CHECK(seen[needed[i]], "no raw key gives scancode %d", (int)needed[i]);
    }
    CHECK(AAR_RawkeyToScancode(0x80) == SDL_SCANCODE_UNKNOWN, "0x80 is not a raw key");
    CHECK(AAR_RawkeyToScancode(0xFFFF) == SDL_SCANCODE_UNKNOWN, "0xFFFF is not a raw key");

    return CHECK_DONE("keymap_test");
}
