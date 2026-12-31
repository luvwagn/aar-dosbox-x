/*
 * Window framebuffer on an AAR display.
 *
 * SDL keeps the framebuffer pointer for the life of the window surface,
 * but an AAR display swaps its front and back buffers on every flip. So
 * SDL draws into a private shadow buffer, and each update copies the
 * changed rectangles into the AAR back buffer, flips, and refreshes the
 * buffer pointers. A panned display can rotate through three pages. Copy
 * all changes since the last time this particular page was drawn.
 *
 * Flips are queued with aar_display_flip_async when the display grants
 * AAR_DISPCAP_ASYNC, so an update never waits for scanout: a waiting flip
 * on the ZZ9000 costs a whole frame (about 16 ms), which DOSBox-X's
 * cycles=max counts as CPU time. While a flip is still pending, an update
 * queues its rectangles; AARSDL_PumpDisplay (called from event
 * pumping and SDL_Delay) presents the newest frame once the flip is done.
 * AARSDL_DISPLAY=sync forces waiting flips, =latest opens in latest mode.
 *
 * AARSDL_SetWindowed asks for the display as a window on the Workbench screen.
 * AAR gives a window only 16- and 32-bit surfaces, so an 8-bit shadow is
 * converted through its palette, and a 32-bit one packed, while it is copied
 * to the back buffer. When the surface has the screen's own pixel format, AAR
 * copies it to the window on the card.
 */
#include "SDL_internal.h"
#include <stdio.h>

#ifdef SDL_VIDEO_DRIVER_DUMMY

#include "video/SDL_sysvideo.h"
#include "events/SDL_keyboard_c.h"
#include "events/SDL_mouse_c.h"
#include "SDL_aarvideo.h"
#include "SDL_aartrace.h"

/* The app asked for a window on the Workbench screen. Not in AAR_display, which
 * a restart of SDL's video clears. */
static SDL_bool want_window;

/* What the last display opened was, for -aarstats. */
static char opened_as[80] = "none";

const char *AARSDL_DisplayNote(void)
{
    return opened_as;
}

static void close_display(void)
{
    if (AAR_display.open) {
        const Uint64 t0 = aar_time_us();
        aar_display_close(AAR_display.surface.id);
        AAR_display.close_us += aar_time_us() - t0;
        AAR_display.open = SDL_FALSE;
        AAR_display.pointer_hidden = SDL_FALSE;  /* the next one starts with a pointer */
    }
    SDL_free(AAR_display.shadow);
    AAR_display.shadow = NULL;
    AAR_display.window = NULL;
    AAR_display.windowed = SDL_FALSE;
}

/* SDL pixel format for the memory layout the AAR display granted. */
static Uint32 format_for_layout(uint32_t layout, SDL_bool *swap16)
{
    *swap16 = SDL_FALSE;
    switch (layout) {
    case AAR_LAYOUT_CLUT8:
        return SDL_PIXELFORMAT_INDEX8;
    case AAR_LAYOUT_BGRA8888:
        return SDL_PIXELFORMAT_ARGB8888; /* bytes B,G,R,A = 0xAARRGGBB little-endian */
    case AAR_LAYOUT_RGBA8888:
        return SDL_PIXELFORMAT_ABGR8888;
    case AAR_LAYOUT_RGB565_LE:
        return SDL_PIXELFORMAT_RGB565;
    case AAR_LAYOUT_BGR565_LE:
        return SDL_PIXELFORMAT_BGR565;
    case AAR_LAYOUT_RGB565_BE:
        *swap16 = SDL_TRUE;
        return SDL_PIXELFORMAT_RGB565;
    case AAR_LAYOUT_BGR565_BE:
        *swap16 = SDL_TRUE;
        return SDL_PIXELFORMAT_BGR565;
    default:
        return SDL_PIXELFORMAT_UNKNOWN;
    }
}

int AARSDL_SetWindowFramebufferFormat(SDL_Window *window, Uint32 format)
{
    if (format != 0 && format != SDL_PIXELFORMAT_INDEX8) {
        return SDL_SetError("AAR: framebuffer format %s not offered", SDL_GetPixelFormatName(format));
    }
    if (format != AAR_display.want_format) {
        AAR_display.want_format = format;
        if (window) {
            window->surface_valid = SDL_FALSE;  /* the next SDL_GetWindowSurface makes a new one */
        }
    }
    return 0;
}

int AARSDL_SetWindowed(SDL_Window *window, SDL_bool windowed)
{
    AAR_display.refused_w = AAR_display.refused_h = 0;  /* ask again */
    if (windowed != want_window) {
        want_window = windowed;
        if (window) {
            window->surface_valid = SDL_FALSE;
        }
    }
    return 0;
}

SDL_bool AARSDL_IsWindowed(void)
{
    return AAR_display.open && AAR_display.windowed;
}

/* A frame of this size, or a smaller one, got no window before. */
static SDL_bool window_refused(int w, int h)
{
    return AAR_display.refused_w > 0 && w >= AAR_display.refused_w && h >= AAR_display.refused_h;
}

/* Opens a w x h display of one format in a window. AAR shows it on a screen of
 * its own when it cannot: that one is closed again. */
static int try_window(int w, int h, uint32_t fmt, uint32_t flags, aar_surface *surface)
{
    const char *no = SDL_getenv("AARSDL_NOWINDOW");
    int rc;

    SDL_zerop(surface);
    rc = aar_display_open((uint32_t)w, (uint32_t)h, fmt, flags | AAR_DISPLAY_WINDOW, surface);
    if (rc != AAR_OK) {
        return rc;
    }
    /* AARSDL_NOWINDOW=1: as if the Workbench screen could not show it (for tests) */
    if (!(surface->caps & AAR_DISPCAP_WINDOW) || (no && *no)) {
        aar_display_close(surface->id);
        SDL_zerop(surface);
        return AAR_E_NOSYS;
    }
    return AAR_OK;
}

/* The display as a window. AAR does not say which pixel format the Workbench
 * screen has, but gives the surface a second page only when it can copy the
 * surface to the window on the card, which takes the same format: so 16-bit is
 * tried first, then 32-bit. With neither, 16-bit has the least to convert and
 * to move for the 68k. */
static int open_window(int w, int h, uint32_t flags, aar_surface *surface)
{
    static const uint32_t formats[2] = { AAR_FMT_RGB565, AAR_FMT_BGRA8888 };
    int i, rc;

    if (AAR_display.window_fmt) {
        return try_window(w, h, AAR_display.window_fmt, flags, surface);
    }
    for (i = 0; i < 2; ++i) {
        rc = try_window(w, h, formats[i], flags, surface);
        if (rc == AAR_OK && surface->back) {
            AAR_display.window_fmt = formats[i];
            return AAR_OK;
        }
        if (rc == AAR_OK) {
            aar_display_close(surface->id);
        } else if (i == 0) {
            return rc;
        }
    }
    AARSDL_TRACE("no copy on the card for this Workbench screen\n");
    AAR_display.window_fmt = AAR_FMT_RGB565;
    return try_window(w, h, AAR_FMT_RGB565, flags, surface);
}

/* The size of a new window: room for the usual DOS modes (720x400 text, 640x400,
 * 640x480) if the Workbench screen has it, and never smaller than the window
 * before. AAR opens each window in the screen's corner, wherever the user moved
 * the last one, so a mode change should not need a new one. AARSDL_CANVAS=0
 * makes each window the frame's own size. */
static void window_size(int w, int h, int *cw, int *ch)
{
    const char *env = SDL_getenv("AARSDL_CANVAS");
    SDL_DisplayMode desktop;

    *cw = w;
    *ch = h;
    if (env && SDL_strcmp(env, "0") == 0) {
        return;
    }
    if (AAR_display.open && AAR_display.windowed) {
        *cw = SDL_max(w, (int)AAR_display.surface.width);
        *ch = SDL_max(h, (int)AAR_display.surface.height);
    }
    *cw = SDL_max(*cw, 720);
    *ch = SDL_max(*ch, 480);
    /* borders and the title bar need some of the screen */
    if (SDL_GetDesktopDisplayMode(0, &desktop) != 0 || *cw > desktop.w - 16 || *ch > desktop.h - 32) {
        *cw = w;
        *ch = h;
    }
}

/* Opens the display for an INDEX8 framebuffer: CLUT8 when granted. */
static int open_indexed(int w, int h, uint32_t flags, aar_surface *surface)
{
    int rc = aar_display_open((uint32_t)w, (uint32_t)h, AAR_FMT_CLUT8,
                              flags | AAR_DISPLAY_PALETTE_SYNC, surface);
    if (rc == AAR_OK) {
        AAR_display.clut = SDL_TRUE;
        return AAR_OK;
    }
    AARSDL_TRACE("CLUT8 display refused (%d), expanding to 32-bit\n", rc);
    AAR_display.clut = SDL_FALSE;
    SDL_zero(*surface);
    return aar_display_open((uint32_t)w, (uint32_t)h, AAR_FMT_BGRA8888, flags, surface);
}

/* The size of the CLUT8 display an INDEX8 framebuffer opens: at least
 * AARSDL_CANVAS (default 800x600, which holds VGA text, 640x400 and 640x480),
 * so that DOS mode changes up to that size keep the same screen: closing and
 * opening a screen on the Amiga takes 0.3 to 0.9 s and flashes the display.
 * 800x600 is a mode that Picasso96 has. For 720x480 it opens the 800x600 one
 * too, and then the lines below the surface belong to nobody: they show what
 * was in the card's memory before, as the client clears neither buffer.
 * AARSDL_CANVAS=0 opens each display at the framebuffer's own size. */
static void canvas_size(int w, int h, int *cw, int *ch)
{
    const char *env = SDL_getenv("AARSDL_CANVAS");
    int dw = 800, dh = 600;

    if (env) {
        if (SDL_strcmp(env, "0") == 0) {
            dw = dh = 0;
        } else if (SDL_sscanf(env, "%dx%d", &dw, &dh) != 2) {
            dw = 800;
            dh = 600;
        }
    }
    *cw = w > dw ? w : dw;
    *ch = h > dh ? h : dh;
}

/* A new INDEX8 framebuffer that fits the open CLUT8 display, or any
 * framebuffer that fits the open window, keeps it. The new shadow invalidates
 * every page, including the border around the old picture. */
static SDL_bool reuse_canvas(SDL_Window *window, int w, int h)
{
    const SDL_bool indexed = AAR_display.want_format == SDL_PIXELFORMAT_INDEX8;
    void *shadow;
    int pitch;

    if (!AAR_display.open || w > (int)AAR_display.surface.width || h > (int)AAR_display.surface.height) {
        return SDL_FALSE;
    }
    if (AAR_display.windowed) {
        const char *env = SDL_getenv("AARSDL_CANVAS");
        if (!want_window ||
            (env && SDL_strcmp(env, "0") == 0 &&
             (w != (int)AAR_display.surface.width || h != (int)AAR_display.surface.height))) {
            return SDL_FALSE;
        }
    } else if (!indexed || !AAR_display.indexed || !AAR_display.clut || SDL_getenv("AARSDL_SCALE") ||
               (want_window && !window_refused(w, h))) {
        return SDL_FALSE;
    }
    pitch = (w * (indexed ? 1 : 4) + 15) & ~15;
    shadow = SDL_calloc(1, (size_t)pitch * (size_t)h);
    if (!shadow) {
        return SDL_FALSE;
    }
    SDL_free(AAR_display.shadow);
    AAR_display.shadow = shadow;
    AAR_display.indexed = indexed;
    AAR_display.sdl_format = indexed ? SDL_PIXELFORMAT_INDEX8 : SDL_PIXELFORMAT_ARGB8888;
    AAR_display.bytes_per_pixel = indexed ? 1 : 4;
    AAR_display.window = window;
    AAR_display.width = w;
    AAR_display.height = h;
    AAR_display.pitch = pitch;
    AAR_display.ox = ((int)AAR_display.surface.width - w) / 2;
    AAR_display.oy = ((int)AAR_display.surface.height - h) / 2;
    SDL_zero(AAR_display.history);
    AAR_display.dirty = SDL_FALSE;
    AAR_display.palette_version = 0;  /* a new surface has a new palette */
    AAR_display.reuses++;
    AARSDL_TRACE("display %ux%u kept for a %dx%d framebuffer\n",
                 (unsigned)AAR_display.surface.width, (unsigned)AAR_display.surface.height, w, h);
    return SDL_TRUE;
}

int AAR_CreateWindowFramebuffer(_THIS, SDL_Window *window, Uint32 *format, void **pixels, int *pitch)
{
    int w, h, rc;
    Uint64 open_t0;
    /* No AAR_DISPLAY_SCALE unless asked for: on the Amiga a scaled display is
     * drawn by aar-run on the 68k, every frame, through WritePixelArray, which
     * made DOSBox-X's frames paint visibly line by line. Unscaled, aar-run opens
     * a screen of the surface's own size, the ARM draws into its bitmap on the
     * card and a flip swaps the buffers. AARSDL_SCALE=1 asks for scaling. */
    uint32_t flags = AAR_DISPLAY_VSYNC;
    const char *mode = SDL_getenv("AARSDL_DISPLAY");
    aar_surface surface;
    SDL_bool swap16, windowed = SDL_FALSE;
    Uint32 sdl_format;
    int win_w, win_h;

    (void)_this;
    SDL_GetWindowSizeInPixels(window, &w, &h);
    if (w <= 0 || h <= 0) {
        return SDL_SetError("AAR: window has no size");
    }
    if (reuse_canvas(window, w, h)) {
        *format = AAR_display.sdl_format;
        *pixels = AAR_display.shadow;
        *pitch = AAR_display.pitch;
        return 0;
    }
    window_size(w, h, &win_w, &win_h);  /* looks at the window that is about to go */
    close_display();
    AARSDL_TRACE("open display %dx%d\n", w, h);

    if (mode && SDL_strcmp(mode, "latest") == 0) {
        flags = AAR_DISPLAY_LATEST;
    }
    if (SDL_getenv("AARSDL_SCALE")) {
        flags |= AAR_DISPLAY_SCALE;
    }
    SDL_zero(surface);
    open_t0 = aar_time_us();
    AAR_display.indexed = AAR_display.want_format == SDL_PIXELFORMAT_INDEX8;
    AAR_display.clut = SDL_FALSE;
    rc = AAR_E_NOSYS;
    if (want_window && !window_refused(w, h)) {
        rc = open_window(win_w, win_h, flags & ~AAR_DISPLAY_SCALE, &surface);
        windowed = rc == AAR_OK;
        if (!windowed) {
            static const char msg[] = "aarsdl: no window on this Workbench screen (it needs 16 or more bits per "
                                      "pixel and room for the picture); using a screen of its own\n";
            if (!AAR_display.refused_w) {
                aar_log(msg, (uint32_t)(sizeof msg - 1));
            }
            AAR_display.refused_w = w;
            AAR_display.refused_h = h;
        }
    }
    if (windowed) {
        /* open */
    } else if (AAR_display.indexed) {
        int cw = w, ch = h;
        if (!(flags & AAR_DISPLAY_SCALE)) {
            canvas_size(w, h, &cw, &ch);
        }
        rc = open_indexed(cw, ch, flags, &surface);
        if (rc == AAR_OK && !AAR_display.clut && (cw != w || ch != h)) {
            /* expanded to 32-bit: no canvas, a display of the frame's size */
            aar_display_close(surface.id);
            SDL_zero(surface);
            rc = open_indexed(w, h, flags, &surface);
        }
    } else {
        rc = aar_display_open((uint32_t)w, (uint32_t)h, AAR_FMT_BGRA8888, flags, &surface);
    }
    AAR_display.open_us += aar_time_us() - open_t0;
    AAR_display.opens++;
    if (rc != AAR_OK) {
        return SDL_SetError("AAR: aar_display_open(%d x %d) failed: %d", w, h, rc);
    }
    sdl_format = format_for_layout(surface.layout, &swap16);
    if (windowed) {
        AARSDL_TRACE("window %ux%u, layout %u, %s\n", (unsigned)surface.width, (unsigned)surface.height,
                     (unsigned)surface.layout, surface.back ? "two pages" : "one page");
        if (surface.layout != AAR_LAYOUT_BGRA8888 && SDL_BYTESPERPIXEL(sdl_format) != 2) {
            sdl_format = SDL_PIXELFORMAT_UNKNOWN;
        } else {
            sdl_format = AAR_display.indexed ? SDL_PIXELFORMAT_INDEX8 : SDL_PIXELFORMAT_ARGB8888;
        }
        swap16 = SDL_FALSE;  /* the conversion writes the layout's byte order */
    } else if (AAR_display.indexed) {
        /* The shadow is 8-bit either way; a 32-bit display gets it expanded. */
        if (!AAR_display.clut && surface.layout != AAR_LAYOUT_BGRA8888) {
            aar_display_close(surface.id);
            return SDL_SetError("AAR: no 8-bit or BGRA8888 display for an INDEX8 framebuffer");
        }
        sdl_format = SDL_PIXELFORMAT_INDEX8;
        swap16 = SDL_FALSE;
    }
    if (sdl_format == SDL_PIXELFORMAT_UNKNOWN) {
        aar_display_close(surface.id);
        return SDL_SetError("AAR: unsupported surface layout %u", (unsigned)surface.layout);
    }

    /* The buffers hold whatever the card's memory had, and the front one is on
     * the screen already: clear both before the first frame comes. */
    if (surface.front) {
        SDL_memset(surface.front, 0, (size_t)surface.pitch * surface.height);
    }
    if (surface.back) {
        SDL_memset(surface.back, 0, (size_t)surface.pitch * surface.height);
    }

    AAR_display.surface = surface;
    AAR_display.open = SDL_TRUE;
    SDL_snprintf(opened_as, sizeof opened_as, "%s %ux%u layout %u, %s, caps %#x", windowed ? "window" : "screen",
                 (unsigned)surface.width, (unsigned)surface.height, (unsigned)surface.layout,
                 surface.back ? "two pages" : "one page", (unsigned)surface.caps);
    AAR_display.window = window;
    AAR_display.width = w;
    AAR_display.height = h;
    AAR_display.sdl_format = sdl_format;
    AAR_display.bytes_per_pixel = SDL_BYTESPERPIXEL(sdl_format);
    AAR_display.swap16 = swap16;
    AAR_display.windowed = windowed;
    AAR_display.out_bpp = surface.layout == AAR_LAYOUT_CLUT8 ? 1 :
                          (surface.layout == AAR_LAYOUT_BGRA8888 || surface.layout == AAR_LAYOUT_RGBA8888) ? 4 : 2;
    AAR_display.pitch = (w * AAR_display.bytes_per_pixel + 15) & ~15;
    SDL_zero(AAR_display.history);
    AAR_display.ox = ((int)surface.width - w) / 2;
    AAR_display.oy = ((int)surface.height - h) / 2;
    if (AAR_display.ox < 0 || AAR_display.oy < 0) {
        AAR_display.ox = AAR_display.oy = 0;
    }
    AAR_display.async = (surface.caps & AAR_DISPCAP_ASYNC) != 0 &&
                        (surface.caps & AAR_DISPCAP_LATEST) == 0 &&
                        !(mode && SDL_strcmp(mode, "sync") == 0);
    AAR_display.pending = SDL_FALSE;
    AAR_display.dirty = SDL_FALSE;
    AAR_display.palette_version = 0;
    AARSDL_TRACE("display caps %#x, %s flips\n", (unsigned)surface.caps,
                 AAR_display.async ? "async" : "waiting");
    AAR_display.shadow = SDL_calloc(1, (size_t)AAR_display.pitch * (size_t)h);
    if (!AAR_display.shadow) {
        close_display();
        return SDL_OutOfMemory();
    }

    if (window->title) {
        aar_display_set_title(surface.id, window->title);
    }
    SDL_SetKeyboardFocus(window);
    SDL_SetMouseFocus(window);
    /* A new display starts with the Amiga's own pointer: tell it what the
     * application asked for, also when the focus did not change just now. */
    SDL_SetCursor(NULL);

    *format = sdl_format;
    *pixels = AAR_display.shadow;
    *pitch = AAR_display.pitch;
    return 0;
}

/* 0xRRGGBB as a 16-bit pixel, to be stored little-endian, of a display's layout. */
static SDL_INLINE Uint16 pack16(uint32_t layout, Uint32 rgb)
{
    Uint16 p;

    if (layout == AAR_LAYOUT_BGR565_BE || layout == AAR_LAYOUT_BGR565_LE) {
        rgb = ((rgb & 0xFFu) << 16) | (rgb & 0xFF00u) | ((rgb >> 16) & 0xFFu);
    }
    p = (Uint16)(((rgb >> 8) & 0xF800u) | ((rgb >> 5) & 0x07E0u) | ((rgb >> 3) & 0x001Fu));
    return (layout == AAR_LAYOUT_RGB565_BE || layout == AAR_LAYOUT_BGR565_BE) ? SDL_Swap16(p) : p;
}

/* A row of palette indices to 16-bit pixels, two to a store: the card's memory
 * takes a store of 32 bits as fast as one of 16. Modes of 320 pixels arrive
 * with each pixel doubled: such a pair is one look-up in lut2. */
static void expand_row16(Uint16 *d, const Uint8 *s, int n, const Uint16 *lut, const Uint32 *lut2)
{
    if (n > 0 && ((size_t)d & 2)) {
        *d++ = lut[*s++];
        --n;
    }
    for (; n >= 8; n -= 8, s += 8, d += 8) {
        Uint32 *q = (Uint32 *)d;
        Uint32 v[2];

        SDL_memcpy(v, s, 8);
#ifdef __GNUC__
        __builtin_prefetch(s + 96);
#endif
        if ((((v[0] ^ (v[0] >> 8)) | (v[1] ^ (v[1] >> 8))) & 0x00FF00FFu) == 0) {
            const Uint32 a = lut2[v[0] & 0xFFu], b = lut2[v[0] >> 24];
            const Uint32 c = lut2[v[1] & 0xFFu], e = lut2[v[1] >> 24];
            q[0] = a;
            q[1] = b;
            q[2] = c;
            q[3] = e;
        } else {
            q[0] = lut[v[0] & 0xFFu] | ((Uint32)lut[(v[0] >> 8) & 0xFFu] << 16);
            q[1] = lut[(v[0] >> 16) & 0xFFu] | ((Uint32)lut[v[0] >> 24] << 16);
            q[2] = lut[v[1] & 0xFFu] | ((Uint32)lut[(v[1] >> 8) & 0xFFu] << 16);
            q[3] = lut[(v[1] >> 16) & 0xFFu] | ((Uint32)lut[v[1] >> 24] << 16);
        }
    }
    while (n-- > 0) {
        *d++ = lut[*s++];
    }
}

static void copy_rect(const SDL_Rect *r, Uint8 *dst_base)
{
    const int bpp = AAR_display.bytes_per_pixel;
    const Uint8 *src = (const Uint8 *)AAR_display.shadow +
                       (size_t)r->y * AAR_display.pitch + (size_t)r->x * bpp;
    Uint8 *dst;

    dst_base += (size_t)AAR_display.oy * AAR_display.surface.pitch +
                (size_t)AAR_display.ox * AAR_display.out_bpp;
    dst = dst_base + (size_t)r->y * AAR_display.surface.pitch + (size_t)r->x * AAR_display.out_bpp;
    const size_t row = (size_t)r->w * bpp;
    int y;

    if (AAR_display.windowed && AAR_display.out_bpp == 2) {
        const uint32_t layout = AAR_display.surface.layout;
        for (y = 0; y < r->h; ++y) {
            if (AAR_display.indexed) {
                expand_row16((Uint16 *)dst, src, r->w, AAR_display.lut16, AAR_display.lut32);
            } else {
                const Uint32 *s = (const Uint32 *)src;
                Uint16 *d = (Uint16 *)dst;
                int x;
                for (x = 0; x < r->w; ++x) {
                    d[x] = pack16(layout, s[x]);
                }
            }
            src += AAR_display.pitch;
            dst += AAR_display.surface.pitch;
        }
        return;
    }
    if (AAR_display.indexed && !AAR_display.clut) {
        /* INDEX8 shadow on a BGRA8888 display: expand through the palette. */
        const Uint8 *s8 = src;
        for (y = 0; y < r->h; ++y) {
            Uint32 *d = (Uint32 *)dst;
            int x;
            for (x = 0; x < r->w; ++x) {
                d[x] = AAR_display.lut[s8[x]];
            }
            s8 += AAR_display.pitch;
            dst += AAR_display.surface.pitch;
        }
        return;
    }
    for (y = 0; y < r->h; ++y) {
        if (AAR_display.swap16) {
            const Uint16 *s = (const Uint16 *)src;
            Uint16 *d = (Uint16 *)dst;
            int x;
            for (x = 0; x < r->w; ++x) {
                d[x] = SDL_Swap16(s[x]);
            }
        } else {
            SDL_memcpy(dst, src, row);
        }
        src += AAR_display.pitch;
        dst += AAR_display.surface.pitch;
    }
}

/* Age zero holds the next flip's changes. Keep the oldest page pointer
 * in that slot until we know whether the page is coming back this flip. */
static AAR_Frame *frame_ago(int age)
{
    const int size = (int)SDL_arraysize(AAR_display.history);
    return &AAR_display.history[(AAR_display.next_frame + size - age) % size];
}

/* SDL can reuse the caller's rectangles as soon as the update returns. */
static void queue_rects(const SDL_Rect *rects, int n)
{
    AAR_Frame *frame = frame_ago(0);
    const SDL_Rect all = { 0, 0, AAR_display.width, AAR_display.height };
    int i;

    if (frame->count < 0) {
        return;
    }
    if (!rects || n <= 0 || n > (int)SDL_arraysize(frame->rects) - frame->count) {
        frame->count = -1;
        return;
    }
    for (i = 0; i < n; ++i) {
        SDL_Rect *r = &frame->rects[frame->count];
        if (SDL_IntersectRect(&rects[i], &all, r)) {
            if (r->w == all.w && r->h == all.h) {
                frame->count = -1;
                return;
            }
            ++frame->count;
        }
    }
}

/* Skip rows covered by a later rectangle. All copies read the same shadow. */
static void copy_uncovered(const SDL_Rect *rect, int age, int first, Uint8 *dst)
{
    const int end = rect->y + rect->h;
    int y = rect->y;

    while (y < end) {
        SDL_Rect part = { rect->x, y, rect->w, end - y };
        int covered = y, a, i;

        for (a = age; a >= 0; --a) {
            const AAR_Frame *frame = frame_ago(a);
            for (i = a == age ? first : 0; i < frame->count; ++i) {
                const SDL_Rect *c = &frame->rects[i];
                if (c->x > rect->x || c->x + c->w < rect->x + rect->w) {
                    continue;
                }
                if (c->y <= y) {
                    covered = SDL_max(covered, c->y + c->h);
                } else if (c->y < part.y + part.h) {
                    part.h = c->y - part.y;
                }
            }
        }
        if (covered > y) {
            y = covered;
            continue;
        }
        copy_rect(&part, dst);
        y += part.h;
    }
}

/* Is the back buffer ours to draw? Collects a finished async flip. */
static int flip_done(void)
{
    int rc;

    if (!AAR_display.pending) {
        return 1;
    }
    rc = aar_display_flip_idle();
    if (rc <= 0) {
        return rc;
    }
    AAR_display.pending = SDL_FALSE;
    rc = aar_display_refresh(&AAR_display.surface);
    if (rc != AAR_OK) {
        AARSDL_TRACE("refresh after async flip failed %d\n", rc);
        return rc;
    }
    return 1;
}

/* Sends the window surface's palette when it changed: to the CLUT8 display,
 * or into the expansion tables for a 16- or 32-bit one. Returns SDL_TRUE when the
 * colors changed and the display has no palette (everything must be copied). */
static SDL_bool sync_palette(void)
{
    const SDL_Surface *surf = AAR_display.window ? AAR_display.window->surface : NULL;
    const SDL_Palette *pal = (surf && surf->format) ? surf->format->palette : NULL;
    Uint32 rgb[256];
    int i, n;

    if (!pal || pal->version == AAR_display.palette_version) {
        return SDL_FALSE;
    }
    AAR_display.palette_version = pal->version;
    n = pal->ncolors < 256 ? pal->ncolors : 256;
    for (i = 0; i < 256; ++i) {
        const SDL_Color c = i < n ? pal->colors[i] : (SDL_Color){ 0, 0, 0, 0 };
        rgb[i] = ((Uint32)c.r << 16) | ((Uint32)c.g << 8) | c.b;
        AAR_display.lut[i] = 0xFF000000u | rgb[i];  /* BGRA8888 bytes = 0xAARRGGBB */
        AAR_display.lut16[i] = pack16(AAR_display.surface.layout, rgb[i]);
        AAR_display.lut32[i] = AAR_display.lut16[i] * 0x10001u;
    }
    if (AAR_display.clut) {
        const Uint64 t0 = aar_time_us();
        const int rc = aar_display_set_palette(AAR_display.surface.id, 0, 256, rgb);
        AAR_display.palette_us += aar_time_us() - t0;
        AAR_display.palette_sets++;
        if (rc != AAR_OK) {
            AARSDL_TRACE("set_palette failed %d\n", rc);
        }
        return SDL_FALSE;
    }
    return SDL_TRUE;
}

static void update_page(Uint8 *dst)
{
    const int size = (int)SDL_arraysize(AAR_display.history);
    const SDL_Rect all = { 0, 0, AAR_display.width, AAR_display.height };
    SDL_bool whole = SDL_FALSE;
    int age, i;

    for (age = 1; age <= size; ++age) {
        if (frame_ago(age - 1)->count < 0) {
            whole = SDL_TRUE;
        }
        if (frame_ago(age)->page == dst) {
            break;
        }
    }
    if (age > size) {
        /* Unknown page, or a new shadow on a reused canvas. */
        if (AAR_display.surface.width > (Uint32)all.w || AAR_display.surface.height > (Uint32)all.h) {
            SDL_memset(dst, 0, (size_t)AAR_display.surface.pitch * AAR_display.surface.height);
        }
        whole = SDL_TRUE;
    }
    if (whole) {
        copy_rect(&all, dst);
        return;
    }
    while (age > 0) {
        const AAR_Frame *frame = frame_ago(--age);
        for (i = 0; i < frame->count; ++i) {
            copy_uncovered(&frame->rects[i], age, i + 1, dst);
        }
    }
}

static int present(void)
{
    AAR_Frame *frame = frame_ago(0);
    Uint8 *dst;
    int rc;
    Uint64 t_copy, t_flip;

    dst = (Uint8 *)(AAR_display.surface.back ? AAR_display.surface.back : AAR_display.surface.front);
    if (!dst) {
        return SDL_SetError("AAR: display has no drawable buffer");
    }
    if (AAR_display.indexed && sync_palette()) {
        frame->count = -1;  /* new colors: without a palette every pixel changes */
    }

    t_copy = aar_time_us();
    update_page(dst);
    frame->page = dst;
    AAR_display.next_frame = (AAR_display.next_frame + 1) % (int)SDL_arraysize(AAR_display.history);
    frame_ago(0)->count = 0;
    AAR_display.dirty = SDL_FALSE;
    ++AAR_display.presented;
    t_flip = aar_time_us();
    AAR_display.copy_us += t_flip - t_copy;
    if (AAR_display.async) {
        rc = aar_display_flip_async(AAR_display.surface.id);
        AAR_display.flip_us += aar_time_us() - t_flip;
        if (rc == AAR_OK) {
            AAR_display.pending = SDL_TRUE;
            return 0;
        }
        /* Not served after all: wait from now on. */
        AARSDL_TRACE("update: async flip failed %d, waiting from now on\n", rc);
        AAR_display.async = SDL_FALSE;
    }
    rc = aar_display_flip(AAR_display.surface.id);
    if (rc != AAR_OK) {
        AARSDL_TRACE("update: flip failed %d\n", rc);
        return SDL_SetError("AAR: aar_display_flip failed: %d", rc);
    }
    rc = aar_display_refresh(&AAR_display.surface);
    if (rc != AAR_OK) {
        return SDL_SetError("AAR: aar_display_refresh failed: %d", rc);
    }
    return 0;
}

/* AARSDL_DUMP=<file> (or a file "aarsdl-dump" in the current directory, which
 * selects "aarsdl-frame.bin"): every frame the application hands over is also written
 * to that file, replacing the one before: "AARSDL <width> <height> <bytes per
 * pixel>\n", 256 palette entries (r, g, b, a) and the pixels, row after row.
 * For tests that compare pictures; it is what the application drew, whether or
 * not the display got round to showing it. */
static void write_frame(SDL_Window *window, const char *path);

static void dump_frame(SDL_Window *window)
{
    static const char *path;
    static int looked;
    FILE *f;

    if (!looked) {
        path = SDL_getenv("AARSDL_DUMP");
        if (!path && (f = fopen("aarsdl-dump", "rb")) != NULL) {
            /* where the environment does not reach the application: a file
             * of this name in the current directory asks for the same */
            fclose(f);
            path = "aarsdl-frame.bin";
        }
        looked = 1;
    }
    if (path) {
        write_frame(window, path);
    }
}

void AARSDL_SaveFrame(const char *path)
{
    if (AAR_display.open && AAR_display.window) {
        write_frame(AAR_display.window, path);
    }
}

static void write_frame(SDL_Window *window, const char *path)
{
    const SDL_Surface *surf = window->surface;
    Uint8 pal[1024];
    FILE *f;
    int y, i;

    if (!surf || !surf->pixels || !(f = fopen(path, "wb"))) {
        return;
    }
    SDL_memset(pal, 0, sizeof pal);
    if (surf->format->palette) {
        for (i = 0; i < surf->format->palette->ncolors && i < 256; i++) {
            pal[4 * i] = surf->format->palette->colors[i].r;
            pal[4 * i + 1] = surf->format->palette->colors[i].g;
            pal[4 * i + 2] = surf->format->palette->colors[i].b;
            pal[4 * i + 3] = 255;
        }
    }
    fprintf(f, "AARSDL %d %d %d\n", surf->w, surf->h, surf->format->BytesPerPixel);
    fwrite(pal, 1, sizeof pal, f);
    for (y = 0; y < surf->h; y++) {
        fwrite((const Uint8 *)surf->pixels + (size_t)y * (size_t)surf->pitch, 1,
               (size_t)surf->w * surf->format->BytesPerPixel, f);
    }
    fclose(f);
}

int AAR_UpdateWindowFramebuffer(_THIS, SDL_Window *window, const SDL_Rect *rects, int numrects)
{
    int rc;

    (void)_this;
    AARSDL_TRACE("update: %d rects, first %d,%d %dx%d\n", numrects,
                 numrects ? rects[0].x : -1, numrects ? rects[0].y : -1,
                 numrects ? rects[0].w : -1, numrects ? rects[0].h : -1);
    if (!AAR_display.open || AAR_display.window != window) {
        AARSDL_TRACE("update: no framebuffer for window %p (open %d, ours %p)\n",
                     (void *)window, AAR_display.open, (void *)AAR_display.window);
        return SDL_SetError("AAR: no framebuffer for this window");
    }

    dump_frame(window);
    queue_rects(rects, numrects);
    rc = flip_done();
    if (rc < 0) {
        return SDL_SetError("AAR: flip state failed: %d", rc);
    }
    if (rc == 0) {
        /* The last frame is still on its way: show this one when it is done. */
        if (AAR_display.dirty) {
            ++AAR_display.dropped;
        }
        AAR_display.dirty = SDL_TRUE;
        return 0;
    }
    return present();
}

void AARSDL_PumpDisplay(void)
{
    if (AAR_display.open && AAR_display.dirty && flip_done() == 1) {
        (void)present();
    }
}

void AARSDL_FlushDisplay(void)
{
    while (AAR_display.open) {
        const int rc = flip_done();
        if (rc < 0) {
            return;
        }
        if (rc == 0) {
            aar_yield();
            continue;
        }
        if (!AAR_display.dirty || present() < 0) {
            return;
        }
    }
}

void AARSDL_GetDisplayOpenStats(Uint32 *opens, Uint32 *reuses, Uint64 *open_us, Uint64 *close_us)
{
    if (opens) {
        *opens = AAR_display.opens;
    }
    if (reuses) {
        *reuses = AAR_display.reuses;
    }
    if (open_us) {
        *open_us = AAR_display.open_us;
    }
    if (close_us) {
        *close_us = AAR_display.close_us;
    }
}

void AARSDL_GetPresentStats(Uint64 *copy_us, Uint64 *flip_us, Uint64 *palette_us, Uint32 *palette_sets)
{
    *copy_us = AAR_display.copy_us;
    *flip_us = AAR_display.flip_us;
    *palette_us = AAR_display.palette_us;
    *palette_sets = AAR_display.palette_sets;
}

void AARSDL_GetDisplayStats(Uint32 *presented, Uint32 *dropped)
{
    if (presented) {
        *presented = AAR_display.presented;
    }
    if (dropped) {
        *dropped = AAR_display.dropped;
    }
}

void AAR_DestroyWindowFramebuffer(_THIS, SDL_Window *window)
{
    (void)_this;
    if (AAR_display.window == window) {
        close_display();
    }
}

SDL_bool AARSDL_PointerHidden(void)
{
    return AAR_display.open && AAR_display.pointer_hidden;
}

const aar_surface *AARSDL_GetSurface(void)
{
    return AAR_display.open ? &AAR_display.surface : NULL;
}

#endif /* SDL_VIDEO_DRIVER_DUMMY */
