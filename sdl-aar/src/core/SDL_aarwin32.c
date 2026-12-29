/*
 * Windows host builds only (the AAR host runner on a PC).
 *
 * When compiled for Windows, a few upstream SDL files take their Windows
 * branch and call helpers from src/core/windows, which this build leaves
 * out. The AAR target never compiles this file's contents.
 */
#include "SDL_internal.h"

#ifdef __WIN32__

int WIN_SetError(const char *prefix)
{
    return SDL_SetError("%s: Windows error", prefix ? prefix : "SDL");
}

#endif
