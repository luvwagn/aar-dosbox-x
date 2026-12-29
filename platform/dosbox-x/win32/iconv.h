/*
 * Windows host runner builds only.
 *
 * On Windows, DOSBox-X compiles src/misc/winiconv.c into dos_programs.cpp,
 * which implements the iconv API on top of Win32, and then includes
 * <iconv.h> for the declarations. MinGW has no iconv.h unless libiconv is
 * installed, so these are winiconv.c's own declarations, with the same
 * linkage (it is compiled as part of a C++ file).
 */
#ifndef DOSBOX_X_AAR_WIN32_ICONV_H
#define DOSBOX_X_AAR_WIN32_ICONV_H

#include <stddef.h>

typedef void *iconv_t;
iconv_t iconv_open(const char *tocode, const char *fromcode);
int iconv_close(iconv_t cd);
size_t iconv(iconv_t cd, char **inbuf, size_t *inbytesleft, char **outbuf, size_t *outbytesleft);

#endif
