/*
 * POSIX-style paths to AmigaDOS paths, for AAR file calls (Amiga images).
 */
#ifndef AARPC_AMIGAPATH_H
#define AARPC_AMIGAPATH_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Writes the AmigaDOS form of `in` to out (outsz bytes with the NUL).
 * Returns 0, or -1 when it does not fit. See amigapath.c for the rules. */
int aarpc_amiga_path(const char *in, char *out, size_t outsz);

#ifdef __cplusplus
}
#endif

#endif
