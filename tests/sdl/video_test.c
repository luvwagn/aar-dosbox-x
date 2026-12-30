/*
 * Module test: the SDL window framebuffer on an AAR display.
 *
 * Draws through SDL_GetWindowSurface / SDL_UpdateWindowSurface(Rects), the
 * calls DOSBox-X uses, and checks the pixels that reach the AAR buffers.
 *
 * With no argument the display waits on every flip (AARSDL_DISPLAY=sync).
 * With "async" flips are queued, and the test flushes before it looks at
 * the front buffer; it also checks that frames handed over while a flip is
 * pending are folded into one that shows the newest content.
 */
#include "SDL.h"
#include "SDL_aar.h"
#include "../check.h"

#define W 320
#define H 200

static Uint32 pixel_at(const aar_surface *s, const void *buf, int x, int y)
{
    const Uint8 *row = (const Uint8 *)buf + (size_t)y * s->pitch;
    return ((const Uint32 *)row)[x];
}

/* Fill a rectangle of the SDL surface with one color. */
static void fill(SDL_Surface *surf, int x, int y, int w, int h, Uint8 r, Uint8 g, Uint8 b)
{
    SDL_Rect rect = { x, y, w, h };
    SDL_FillRect(surf, &rect, SDL_MapRGB(surf->format, r, g, b));
}

/* The color the AAR buffer must hold for an RGB value (BGRA8888 layout). */
static Uint32 aar_color(Uint8 r, Uint8 g, Uint8 b)
{
    return 0xFF000000u | ((Uint32)r << 16) | ((Uint32)g << 8) | b;
}

int aar_main(int argc, char **argv)
{
    SDL_Window *win;
    SDL_Surface *surf;
    const aar_surface *s;
    SDL_Rect small = { 10, 20, 30, 40 };
    const SDL_bool async = argc > 1 && SDL_strcmp(argv[1], "async") == 0;

    if (!async) {
        SDL_setenv("AARSDL_DISPLAY", "sync", 1);
    }
    CHECK(SDL_Init(SDL_INIT_VIDEO) == 0, "SDL_Init: %s", SDL_GetError());
    CHECK(SDL_GetCurrentVideoDriver() && SDL_strcmp(SDL_GetCurrentVideoDriver(), "aar") == 0, "video driver is %s",
          SDL_GetCurrentVideoDriver() ? SDL_GetCurrentVideoDriver() : "(none)");

    win = SDL_CreateWindow("video_test", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, W, H, 0);
    CHECK(win != NULL, "SDL_CreateWindow: %s", SDL_GetError());
    if (!win) {
        return CHECK_DONE("video_test");
    }
    surf = SDL_GetWindowSurface(win);
    CHECK(surf != NULL, "SDL_GetWindowSurface: %s", SDL_GetError());
    if (!surf) {
        return CHECK_DONE("video_test");
    }
    CHECK(surf->w == W && surf->h == H, "surface is %dx%d", surf->w, surf->h);

    s = AARSDL_GetSurface();
    CHECK(s != NULL, "no AAR display behind the window");
    if (!s) {
        return CHECK_DONE("video_test");
    }
    CHECK(s->width == W && s->height == H, "AAR display is %ux%u", (unsigned)s->width, (unsigned)s->height);
    CHECK(s->layout == AAR_LAYOUT_BGRA8888 || s->layout == AAR_LAYOUT_RGBA8888,
          "layout %u", (unsigned)s->layout);
    CHECK(surf->format->format == SDL_PIXELFORMAT_ARGB8888 || s->layout != AAR_LAYOUT_BGRA8888,
          "SDL format %s for BGRA8888", SDL_GetPixelFormatName(surf->format->format));

    /* Frame 1: whole-window update with a red background and a green box. */
    fill(surf, 0, 0, W, H, 255, 0, 0);
    fill(surf, small.x, small.y, small.w, small.h, 0, 255, 0);
    CHECK(SDL_UpdateWindowSurface(win) == 0, "update 1: %s", SDL_GetError());
    AARSDL_FlushDisplay();
    s = AARSDL_GetSurface();
    CHECK(pixel_at(s, s->front, 0, 0) == aar_color(255, 0, 0), "frame 1 background 0x%08X",
          (unsigned)pixel_at(s, s->front, 0, 0));
    CHECK(pixel_at(s, s->front, 15, 25) == aar_color(0, 255, 0), "frame 1 box 0x%08X",
          (unsigned)pixel_at(s, s->front, 15, 25));
    CHECK(pixel_at(s, s->front, W - 1, H - 1) == aar_color(255, 0, 0), "frame 1 last pixel");

    /* Frame 2: only a blue strip changes, sent as one rectangle. */
    fill(surf, 100, 100, 50, 10, 0, 0, 255);
    {
        SDL_Rect strip = { 100, 100, 50, 10 };
        CHECK(SDL_UpdateWindowSurfaceRects(win, &strip, 1) == 0, "update 2: %s", SDL_GetError());
    }
    AARSDL_FlushDisplay();
    s = AARSDL_GetSurface();
    CHECK(pixel_at(s, s->front, 120, 105) == aar_color(0, 0, 255), "frame 2 strip");
    /* Even with double buffering, frame 1's content must still be there. */
    CHECK(pixel_at(s, s->front, 15, 25) == aar_color(0, 255, 0), "frame 2 lost the box: 0x%08X",
          (unsigned)pixel_at(s, s->front, 15, 25));
    CHECK(pixel_at(s, s->front, 0, 0) == aar_color(255, 0, 0), "frame 2 lost the background");

    /* Frame 3: another small change; frames 1 and 2 must both survive. */
    fill(surf, 200, 150, 5, 5, 255, 255, 255);
    {
        SDL_Rect dot = { 200, 150, 5, 5 };
        CHECK(SDL_UpdateWindowSurfaceRects(win, &dot, 1) == 0, "update 3: %s", SDL_GetError());
    }
    AARSDL_FlushDisplay();
    s = AARSDL_GetSurface();
    CHECK(pixel_at(s, s->front, 202, 152) == aar_color(255, 255, 255), "frame 3 dot");
    CHECK(pixel_at(s, s->front, 120, 105) == aar_color(0, 0, 255), "frame 3 lost the strip");
    CHECK(pixel_at(s, s->front, 15, 25) == aar_color(0, 255, 0), "frame 3 lost the box");

    /* Async: updates handed over while a flip is pending are folded, and the
     * newest content still reaches the screen once the flip is done. */
    if (async) {
        Uint32 presented0, dropped0, presented1, dropped1;
        SDL_Rect a = { 0, 190, 10, 10 }, b = { 300, 0, 10, 10 };
        CHECK((s->caps & AAR_DISPCAP_ASYNC) != 0, "async test without AAR_DISPCAP_ASYNC");
        AARSDL_GetDisplayStats(&presented0, &dropped0);
        fill(surf, a.x, a.y, a.w, a.h, 0, 255, 255);
        CHECK(SDL_UpdateWindowSurfaceRects(win, &a, 1) == 0, "update 4");
        fill(surf, b.x, b.y, b.w, b.h, 255, 0, 255);
        CHECK(SDL_UpdateWindowSurfaceRects(win, &b, 1) == 0, "update 5");
        fill(surf, 0, 0, 5, 5, 255, 255, 0);
        CHECK(SDL_UpdateWindowSurface(win) == 0, "update 6");
        AARSDL_GetDisplayStats(&presented1, &dropped1);
        CHECK(presented1 == presented0 + 1, "updates 4-6 flipped %u times before the flush",
              (unsigned)(presented1 - presented0));
        CHECK(dropped1 == dropped0 + 1, "updates 4-6 folded %u frames", (unsigned)(dropped1 - dropped0));
        AARSDL_FlushDisplay();
        s = AARSDL_GetSurface();
        CHECK(pixel_at(s, s->front, 5, 195) == aar_color(0, 255, 255), "update 4 missing");
        CHECK(pixel_at(s, s->front, 305, 5) == aar_color(255, 0, 255), "update 5 missing");
        CHECK(pixel_at(s, s->front, 2, 2) == aar_color(255, 255, 0), "update 6 missing");
        CHECK(pixel_at(s, s->front, 202, 152) == aar_color(255, 255, 255), "folded frames lost the dot");
    }

    /* A new window size reopens the display at that size. */
    SDL_SetWindowSize(win, 640, 480);
    surf = SDL_GetWindowSurface(win);
    CHECK(surf && surf->w == 640 && surf->h == 480, "resized surface");
    s = AARSDL_GetSurface();
    CHECK(s && s->width == 640 && s->height == 480, "resized AAR display");

    /* The pointer: hidden when asked for, and still hidden on a display opened later. */
    CHECK(!AARSDL_PointerHidden(), "pointer hidden without a request");
    SDL_ShowCursor(SDL_DISABLE);
    CHECK(AARSDL_PointerHidden(), "pointer not hidden");
    {
        SDL_SetWindowSize(win, 1024, 768);
        surf = SDL_GetWindowSurface(win);
        s = AARSDL_GetSurface();
        CHECK(surf && s && s->width == 1024, "display not reopened");
        CHECK(AARSDL_PointerHidden(), "pointer back on the reopened display");
        SDL_ShowCursor(SDL_ENABLE);
        CHECK(!AARSDL_PointerHidden(), "pointer not shown again");
        SDL_SetWindowSize(win, 640, 480);
        surf = SDL_GetWindowSurface(win);
    }

    /* An 8-bit indexed framebuffer: a CLUT8 display, pixels copied as they are. */
    CHECK(AARSDL_SetWindowFramebufferFormat(win, SDL_PIXELFORMAT_INDEX8) == 0, "INDEX8 refused: %s",
          SDL_GetError());
    surf = SDL_GetWindowSurface(win);
    CHECK(surf && surf->format->format == SDL_PIXELFORMAT_INDEX8, "INDEX8 surface: %s",
          surf ? SDL_GetPixelFormatName(surf->format->format) : SDL_GetError());
    if (surf && surf->format->palette) {
        const SDL_Color colors[3] = { { 0, 0, 0, 255 }, { 255, 0, 0, 255 }, { 0, 0, 255, 255 } };
        SDL_Rect box = { 8, 8, 16, 16 };
        SDL_SetPaletteColors(surf->format->palette, colors, 0, 3);
        SDL_FillRect(surf, NULL, 1);
        SDL_FillRect(surf, &box, 2);
        CHECK(SDL_UpdateWindowSurface(win) == 0, "indexed update: %s", SDL_GetError());
        AARSDL_FlushDisplay();
        s = AARSDL_GetSurface();
        CHECK(s && s->layout == AAR_LAYOUT_CLUT8, "indexed display layout %u", s ? (unsigned)s->layout : 0u);
        if (s && s->layout == AAR_LAYOUT_CLUT8) {
            /* the frame is centred on a display of at least 800x600 */
            const int ox = ((int)s->width - surf->w) / 2, oy = ((int)s->height - surf->h) / 2;
            const Uint8 *f = (const Uint8 *)s->front + (size_t)oy * s->pitch + ox;
            CHECK(s->width >= 800 && s->height >= 600, "canvas %ux%u", (unsigned)s->width, (unsigned)s->height);
            CHECK(f[0] == 1 && f[10 * s->pitch + 10] == 2, "indexed pixels %u %u", f[0], f[10 * s->pitch + 10]);
            /* a smaller indexed framebuffer keeps the same display */
            {
                const uint32_t id = s->id;
                SDL_SetWindowSize(win, 320, 200);
                surf = SDL_GetWindowSurface(win);
                s = AARSDL_GetSurface();
                CHECK(surf && surf->w == 320 && s && s->id == id && s->width >= 800, "display not kept");
                if (surf && surf->format->palette) {
                    SDL_SetPaletteColors(surf->format->palette, colors, 0, 3);
                    SDL_FillRect(surf, NULL, 2);
                    CHECK(SDL_UpdateWindowSurface(win) == 0, "kept update");
                    AARSDL_FlushDisplay();
                    s = AARSDL_GetSurface();
                    f = (const Uint8 *)s->front;
                    CHECK(f[0] == 0, "border not cleared: %u", f[0]);
                    CHECK(f[(size_t)((s->height - 200) / 2) * s->pitch + (s->width - 320) / 2] == 2, "centred frame");
                }
            }
        }
    }
    CHECK(AARSDL_SetWindowFramebufferFormat(win, 0) == 0, "back to 32-bit");
    surf = SDL_GetWindowSurface(win);
    CHECK(surf && SDL_BYTESPERPIXEL(surf->format->format) == 4, "32-bit surface again");

    SDL_DestroyWindow(win);
    CHECK(AARSDL_GetSurface() == NULL, "display still open after SDL_DestroyWindow");
    SDL_Quit();
    return CHECK_DONE("video_test");
}
