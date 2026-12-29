/* The Amiga's time zone for localtime(): see timezone.c. */
#ifndef AARPC_TIMEZONE_H
#define AARPC_TIMEZONE_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The POSIX TZ string for an offset in minutes east of UTC; -1 when it is a day or more. */
int aarpc_format_tz(char *buf, size_t size, int offset_east_min);

/* Sets TZ from the Amiga's locale. Before the first localtime(). */
void aarpc_set_timezone(void);

#ifdef __cplusplus
}
#endif
#endif
