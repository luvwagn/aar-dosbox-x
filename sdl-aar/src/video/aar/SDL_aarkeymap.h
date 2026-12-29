#ifndef SDL_aarkeymap_h_
#define SDL_aarkeymap_h_

#include "SDL_scancode.h"

/* Amiga raw key code (up bit removed, 0x00-0x7F) to SDL scancode.
 * Returns SDL_SCANCODE_UNKNOWN for codes with no PC equivalent. */
extern SDL_Scancode AAR_RawkeyToScancode(unsigned int rawkey);

#endif
