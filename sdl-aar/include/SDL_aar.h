/*
 * AAR-specific additions to SDL 2, for platform glue and tests.
 *
 * None of these names start with SDL_, so the AARSDL_ rename used on the
 * host runner does not touch them.
 */
#ifndef SDL_aar_h_
#define SDL_aar_h_

#include "SDL_stdinc.h"
#include "SDL_scancode.h"
#include "SDL_video.h"
#include <aar/app.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Amiga raw key code (up bit removed) to SDL scancode. */
extern SDL_Scancode AAR_RawkeyToScancode(unsigned int rawkey);

/* Translate one AAR event into SDL events, exactly as the video driver's
 * event pump does. Tests use it to inject input without a real keyboard. */
extern void AARSDL_DispatchEvent(const aar_event *ev);

/* The AAR display behind the current window framebuffer, or NULL when no
 * framebuffer is open. Valid until the next window update or resize. */
extern const aar_surface *AARSDL_GetSurface(void);

/* Has the open display been told to hide the host's pointer? */
extern SDL_bool AARSDL_PointerHidden(void);

/* Run the SDL audio callback until the AAR ring is full. The video event
 * pump and SDL_Delay call this; an app with a long busy loop can call it
 * too. Returns the number of frames written. */
extern Uint32 AARSDL_PumpAudio(void);

/* When set: how many frames the callback has ready. The pump then leaves the
 * ring to drain while the app is late, instead of filling it with silence, and
 * asks for more than there is only when the ring is about to run dry. */
extern Uint32 (*AARSDL_AudioReady)(void);
/* Free frames in the ring. */
extern Uint32 AARSDL_AudioRoom(void);

/* For tests: keep the next <seconds> of what goes to the ring, and write it. */
extern void AARSDL_AudioTapStart(Uint32 seconds);
extern void AARSDL_AudioTapWrite(const char *path);

/* Run SDL_AddTimer callbacks that are due. The video event pump and
 * SDL_Delay call this. Returns the number of callbacks run. */
extern int AARSDL_RunTimers(void);

/* Ends the app (exit(0)) when it has not ended AARSDL_STOP_GRACE_MS (3 s)
 * after the SDL_QUIT that an AAR stop request became. The video event pump
 * and SDL_Delay call this. */
extern void AARSDL_CheckStopDeadline(void);

/* Present a frame that waited for an earlier flip, once that flip is done.
 * Called from event pumping and SDL_Delay; cheap when there is nothing to do. */
extern void AARSDL_PumpDisplay(void);
/* The window framebuffer format for the next SDL_GetWindowSurface:
 * SDL_PIXELFORMAT_INDEX8 for an 8-bit indexed surface (an AAR CLUT8 display
 * when the platform has one; its palette is the surface's palette), or 0
 * for the default 32-bit one. A change makes SDL create the surface again. */
extern int AARSDL_SetWindowFramebufferFormat(SDL_Window *window, Uint32 format);

/* Show the display in a window on the Workbench screen (SDL_TRUE) or on a screen
 * of its own (SDL_FALSE, the default) from the next SDL_GetWindowSurface on. A
 * Workbench screen that cannot take it (fewer than 16 bits per pixel, or too
 * small) leaves it on its own screen: AARSDL_IsWindowed says what is open. Call
 * after SDL_Init; window may be NULL when there is none yet. */
extern int AARSDL_SetWindowed(SDL_Window *window, SDL_bool windowed);
extern SDL_bool AARSDL_IsWindowed(void);
/* The last display opened, in words: window or screen, size, layout, pages. */
extern const char *AARSDL_DisplayNote(void);

/* Wait until every frame handed to SDL is on screen (no flip pending). */
extern void AARSDL_FlushDisplay(void);
extern void AARSDL_GetDisplayStats(Uint32 *presented, Uint32 *dropped);
/* Time spent in presents: copying to the display, flipping, sending palettes. */
extern void AARSDL_GetPresentStats(Uint64 *copy_us, Uint64 *flip_us, Uint64 *palette_us, Uint32 *palette_sets);
/* Display opens so far and the time spent opening and closing displays. */
extern void AARSDL_GetDisplayOpenStats(Uint32 *opens, Uint32 *reuses, Uint64 *open_us, Uint64 *close_us);

/* Write the newest frame to a file, in the format of AARSDL_DUMP. */
extern void AARSDL_SaveFrame(const char *path);
/* Called at each event pump, when set. */
extern void (*AARSDL_PumpHook)(void);
/* Microseconds spent waiting in SDL_Delay so far. */
extern Uint64 AARSDL_DelayTime;

/* The AAR audio ring of the open SDL audio device, or NULL. */
extern const aar_audio *AARSDL_GetAudio(void);

#ifdef __cplusplus
}
#endif

#endif /* SDL_aar_h_ */
