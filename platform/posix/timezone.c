/*
 * The Amiga's time zone for localtime() (Amiga builds only).
 *
 * AAR gives the wall clock in UTC: aar-run takes the Amiga's clock, which is
 * local time, and adds the offset of the Locale preferences. newlib's
 * localtime() knows the offset only from TZ, and without it answers UTC: the
 * emulated PC's clock was then wrong by the user's offset (8 hours ahead in
 * California), and so were the dates of files on mounted folders.
 *
 * TZ is set even when the Amiga has an ENV:TZ. The offset used here must be
 * the one aar-run added, so that the two cancel out and DOS and Windows show
 * the Amiga's clock whatever the preferences say, summer time included. For
 * the same reason an unknown offset (no locale.library) means 0.
 */
#include <aar/app.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#include "timezone.h"

int setenv(const char *name, const char *value, int overwrite);
void tzset(void);

int aarpc_format_tz(char *buf, size_t size, int offset_east_min)
{
    /* POSIX counts west of Greenwich, so the sign turns round */
    const unsigned min = offset_east_min < 0 ? 0u - (unsigned)offset_east_min : (unsigned)offset_east_min;
    int n;

    if (min >= 24u * 60u) {
        return -1;
    }
    n = snprintf(buf, size, "AMI%c%u:%02u", offset_east_min > 0 ? '-' : '+', min / 60u, min % 60u);
    return n > 0 && (size_t)n < size ? 0 : -1;
}

void aarpc_set_timezone(void)
{
    aar_locale_info li = {0};
    char tz[16];

    li.size = sizeof li;
    if (aar_get_locale_info(&li) != AAR_OK) {
        return;
    }
    if (!(li.flags & AAR_LOCALEF_OFFSET_KNOWN)) {
        li.utc_offset_min = 0;
    }
    if (aarpc_format_tz(tz, sizeof tz, (int)li.utc_offset_min) != 0) {
        fprintf(stderr, "aarpc: time zone offset of %d minutes ignored\n", (int)li.utc_offset_min);
        return;
    }
    if (setenv("TZ", tz, 1) == 0) {
        tzset();
    }
}
