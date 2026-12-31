#ifndef SDL_aarvideo_h_
#define SDL_aarvideo_h_

#include "SDL_internal.h"
#include "video/SDL_sysvideo.h"
#include <aar/app.h>

typedef struct AAR_Frame
{
    void *page;               /* buffer this frame was copied to */
    SDL_Rect rects[16];       /* clipped changes since the previous flip */
    int count;                /* -1: the whole frame changed */
} AAR_Frame;

/* One AAR display per app: the window that owns the framebuffer. */
typedef struct AAR_Display
{
    SDL_bool open;
    aar_surface surface;      /* refreshed after every flip */
    SDL_Window *window;       /* window whose framebuffer this is */
    void *shadow;             /* SDL draws here; copied to the AAR back buffer */
    int width, height, pitch; /* shadow geometry */
    Uint32 sdl_format;        /* SDL pixel format of the shadow */
    int bytes_per_pixel;      /* of the shadow */
    int out_bpp;              /* of the AAR display */
    SDL_bool swap16;          /* AAR layout is big-endian RGB565: swap on copy */
    AAR_Frame history[3];     /* the ZZ9000 can pan between three pages */
    int next_frame;           /* slot accumulating updates for the next flip */
    SDL_bool async;           /* flips are queued with aar_display_flip_async */
    SDL_bool pending;         /* a queued flip has not been shown yet */
    SDL_bool dirty;           /* the shadow holds a frame that was not presented */
    Uint32 presented, dropped;/* frames flipped / frames folded into a later one */
    Uint32 opens, reuses;     /* aar_display_open calls (and their time), displays kept */
    Uint64 open_us, close_us;
    Uint64 copy_us, flip_us, palette_us; /* time in presents: copying, flipping, palette */
    Uint32 palette_sets;
    Uint32 want_format;       /* framebuffer format the app asked for (0: 32-bit) */
    SDL_bool windowed;        /* the open display is a window on the Workbench screen */
    int refused_w, refused_h; /* frame size that got no window (0: none refused) */
    Uint32 window_fmt;        /* AAR_FMT_* the platform copies to the window on the card (0: not known) */
    int ox, oy;               /* where the shadow sits on a larger display */
    SDL_bool indexed;         /* the shadow is SDL_PIXELFORMAT_INDEX8 */
    SDL_bool clut;            /* ... and the AAR display is CLUT8 (else we expand) */
    SDL_bool pointer_hidden;  /* the open display was told to hide its pointer */
    Uint32 palette_version;   /* SDL palette version last sent / expanded */
    Uint32 lut[256];          /* INDEX8 on a 32-bit display: index -> BGRA8888 */
    Uint16 lut16[256];        /* INDEX8 on a 16-bit display: index -> pixel in the display's layout */
    Uint32 lut32[256];        /* ... and the same pixel twice */
} AAR_Display;

extern AAR_Display AAR_display;

extern int AAR_CreateWindowFramebuffer(_THIS, SDL_Window *window, Uint32 *format, void **pixels, int *pitch);
extern int AAR_UpdateWindowFramebuffer(_THIS, SDL_Window *window, const SDL_Rect *rects, int numrects);
extern void AAR_DestroyWindowFramebuffer(_THIS, SDL_Window *window);
extern void AAR_PumpEvents(_THIS);

#endif
