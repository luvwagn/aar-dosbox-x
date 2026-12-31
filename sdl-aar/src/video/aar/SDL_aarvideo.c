/*
 * SDL 2 video driver for AAR.
 *
 * SDL's driver table already has a "dummy" slot (SDL_VIDEO_DRIVER_DUMMY).
 * This file provides DUMMY_bootstrap in place of src/video/dummy, so SDL's
 * own sources need no change; the driver still reports its name as "aar".
 *
 * Drawing goes through the window framebuffer (SDL_GetWindowSurface /
 * SDL_UpdateWindowSurface), which is what DOSBox-X uses for output=surface.
 */
#include "SDL_internal.h"

#ifdef SDL_VIDEO_DRIVER_DUMMY

#include "SDL_video.h"
#include "SDL_mouse.h"
#include "video/SDL_sysvideo.h"
#include "video/SDL_pixels_c.h"
#include "events/SDL_events_c.h"
#include "events/SDL_mouse_c.h"

#include "SDL_aarvideo.h"
#include "SDL_aartrace.h"

#define AARVID_DRIVER_NAME "aar"

AAR_Display AAR_display;

static int AAR_SetRelativeMouseMode(SDL_bool enabled)
{
    /* AAR sends deltas unless the display asked for absolute positions,
     * which this driver never does, so relative mode needs no work. */
    (void)enabled;
    return 0;
}

static int AAR_ShowCursor(SDL_Cursor *cursor)
{
    /* The Amiga shows the active window's pointer everywhere on the screen: with
     * the display in a window, hiding it is only right while the mouse is captured. */
    if (!cursor && AAR_display.open && AAR_display.windowed && !SDL_GetMouse()->relative_mode) {
        cursor = SDL_GetMouse()->def_cursor;
    }
    AARSDL_TRACE("pointer %s (display %s)\n", cursor ? "shown" : "hidden",
                 AAR_display.open ? "open" : "closed");
    if (AAR_display.open) {
        const int rc = aar_display_pointer(AAR_display.surface.id,
                                           cursor ? AAR_POINTER_DEFAULT : AAR_POINTER_HIDDEN, NULL);
        if (rc == AAR_OK) {
            AAR_display.pointer_hidden = cursor ? SDL_FALSE : SDL_TRUE;
        } else {
            AARSDL_TRACE("pointer refused: %d\n", rc);
        }
    }
    return 0;
}

static SDL_Cursor *AAR_CreateDefaultCursor(void)
{
    SDL_Cursor *cursor = (SDL_Cursor *)SDL_calloc(1, sizeof(*cursor));
    if (!cursor) {
        SDL_OutOfMemory();
    }
    return cursor;
}

static void AAR_FreeCursor(SDL_Cursor *cursor)
{
    SDL_free(cursor);
}

static void AAR_SetWindowTitle(_THIS, SDL_Window *window)
{
    (void)_this;
    if (AAR_display.open && AAR_display.window == window && window->title) {
        aar_display_set_title(AAR_display.surface.id, window->title);
    }
}

static int AAR_VideoInit(_THIS)
{
    SDL_DisplayMode desktop;
    aar_display_mode modes[32];
    uint32_t count = 0, i;
    SDL_Mouse *mouse = SDL_GetMouse();

    SDL_zero(desktop);
    desktop.format = SDL_PIXELFORMAT_ARGB8888;
    desktop.w = 640;
    desktop.h = 480;

    /* The preferred mode is the client's native size: use it as the desktop. */
    if (aar_display_modes(modes, SDL_arraysize(modes), &count) == AAR_OK ||
        count > 0) {
        if (count > SDL_arraysize(modes)) {
            count = SDL_arraysize(modes);
        }
        for (i = 0; i < count; ++i) {
            if (modes[i].flags & AAR_MODEF_PREFERRED) {
                desktop.w = (int)modes[i].width;
                desktop.h = (int)modes[i].height;
                desktop.refresh_rate = (int)(modes[i].refresh_mhz / 1000);
            }
        }
    }
    if (SDL_AddBasicVideoDisplay(&desktop) < 0) {
        return -1;
    }
    for (i = 0; i < count; ++i) {
        SDL_DisplayMode mode;
        SDL_zero(mode);
        mode.format = SDL_PIXELFORMAT_ARGB8888;
        mode.w = (int)modes[i].width;
        mode.h = (int)modes[i].height;
        mode.refresh_rate = (int)(modes[i].refresh_mhz / 1000);
        SDL_AddDisplayMode(&_this->displays[0], &mode);
    }

    mouse->SetRelativeMouseMode = AAR_SetRelativeMouseMode;
    mouse->ShowCursor = AAR_ShowCursor;
    mouse->CreateCursor = NULL;
    mouse->FreeCursor = AAR_FreeCursor;
    SDL_SetDefaultCursor(AAR_CreateDefaultCursor());

    SDL_zero(AAR_display);
    AAR_display.prev_count = -1;
    return 0;
}

static void AAR_VideoQuit(_THIS)
{
    (void)_this;
    if (AAR_display.open) {
        aar_display_close(AAR_display.surface.id);
    }
    SDL_free(AAR_display.shadow);
    {
        /* keep the counters for AARSDL_GetDisplayStats after SDL_Quit */
        const Uint32 opens = AAR_display.opens, reuses = AAR_display.reuses;
        const Uint32 presented = AAR_display.presented, dropped = AAR_display.dropped;
        const Uint64 open_us = AAR_display.open_us, close_us = AAR_display.close_us;
        const Uint64 copy_us = AAR_display.copy_us, flip_us = AAR_display.flip_us;
        const Uint64 palette_us = AAR_display.palette_us;
        const Uint32 palette_sets = AAR_display.palette_sets;
        SDL_zero(AAR_display);
        AAR_display.copy_us = copy_us;
        AAR_display.flip_us = flip_us;
        AAR_display.palette_us = palette_us;
        AAR_display.palette_sets = palette_sets;
        AAR_display.opens = opens;
        AAR_display.reuses = reuses;
        AAR_display.presented = presented;
        AAR_display.dropped = dropped;
        AAR_display.open_us = open_us;
        AAR_display.close_us = close_us;
    }
}

static void AAR_DeleteDevice(SDL_VideoDevice *device)
{
    SDL_free(device);
}

static SDL_VideoDevice *AAR_CreateDevice(void)
{
    SDL_VideoDevice *device = (SDL_VideoDevice *)SDL_calloc(1, sizeof(SDL_VideoDevice));
    if (!device) {
        SDL_OutOfMemory();
        return NULL;
    }
    device->VideoInit = AAR_VideoInit;
    device->VideoQuit = AAR_VideoQuit;
    device->PumpEvents = AAR_PumpEvents;
    device->SetWindowTitle = AAR_SetWindowTitle;
    device->CreateWindowFramebuffer = AAR_CreateWindowFramebuffer;
    device->UpdateWindowFramebuffer = AAR_UpdateWindowFramebuffer;
    device->DestroyWindowFramebuffer = AAR_DestroyWindowFramebuffer;
    device->free = AAR_DeleteDevice;
    return device;
}

VideoBootStrap DUMMY_bootstrap = {
    AARVID_DRIVER_NAME, "SDL video driver for AAR",
    AAR_CreateDevice,
    NULL /* no message boxes yet; aar_requester could provide them */
};

#endif /* SDL_VIDEO_DRIVER_DUMMY */
