/*
 * Module test: a stop request becomes SDL_QUIT.
 *
 * Run with --frames 3: the host runner raises its stop flag after the third
 * presented frame, without necessarily queueing AAR_EV_STOP. The SDL driver
 * must still deliver SDL_QUIT, which is how DOSBox-X learns to exit.
 */
#include "SDL.h"
#include "SDL_aar.h"
#include "../check.h"

int aar_main(int argc, char **argv)
{
    SDL_Window *win;
    SDL_Surface *surf;
    SDL_Event e;
    int frame, quit_at = -1;

    (void)argc;
    (void)argv;
    CHECK(SDL_Init(SDL_INIT_VIDEO) == 0, "SDL_Init: %s", SDL_GetError());
    win = SDL_CreateWindow("stop_test", 0, 0, 64, 64, 0);
    surf = win ? SDL_GetWindowSurface(win) : NULL;
    CHECK(surf != NULL, "window: %s", SDL_GetError());
    if (!surf) {
        return CHECK_DONE("stop_test");
    }
    for (frame = 0; frame < 200 && quit_at < 0; ++frame) {
        SDL_FillRect(surf, NULL, SDL_MapRGB(surf->format, (Uint8)frame, 0, 0));
        SDL_UpdateWindowSurface(win);
        SDL_Delay(1); /* like an app's frame pacing: lets queued flips finish */
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) {
                quit_at = frame;
            }
        }
    }
    CHECK(quit_at >= 0, "no SDL_QUIT after %d frames", frame);
    CHECK(quit_at <= 10, "SDL_QUIT only after frame %d", quit_at);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return CHECK_DONE("stop_test");
}
