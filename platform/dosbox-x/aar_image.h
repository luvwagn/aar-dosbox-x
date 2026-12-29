/*
 * Forced into every DOSBox-X source file of an Amiga image (see
 * cmake/dosbox-x.cmake). AAR's bare-metal C library has PATH_MAX and, through
 * platform/posix, the byte-order helpers; DOSBox-X expects both to arrive
 * through other headers, as they do on Linux, and some of its C files read
 * them before any config.h.
 */
#ifndef DOSBOX_X_AAR_IMAGE_H
#define DOSBOX_X_AAR_IMAGE_H
/* An Amiga image is position independent and nothing but its entry point is
 * exported. -fvisibility=hidden only covers what a file defines; with this,
 * the globals a file merely declares are hidden as well, and are addressed
 * relative to the pc instead of through the GOT (one load less per access,
 * everywhere). cmake/dosbox-x.cmake defines the macro with the option. */
#ifdef DOSBOX_AAR_HIDDEN_DECLS
#pragma GCC visibility push(hidden)
#endif
#include <limits.h>
#include <endian.h>
/* newlib shows PATH_MAX to some language modes only */
#ifndef PATH_MAX
#define PATH_MAX 1024
#endif
/* platform/posix/clock.c; newlib declares it only with _POSIX_TIMERS */
#include <time.h>
#if !defined(_POSIX_TIMERS)
#ifdef __cplusplus
extern "C"
#endif
int clock_gettime(clockid_t clock_id, struct timespec *tp);
#endif
#endif
