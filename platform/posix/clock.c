/*
 * clock_gettime() for AAR (Amiga builds only). newlib declares it only with
 * _POSIX_TIMERS, which the AAR C library does not set; aar_image.h declares
 * it for DOSBox-X.
 */
#include <aar/app.h>
#include <errno.h>
#include <sys/time.h>
#include <time.h>

/* newlib names it only with _POSIX_MONOTONIC_CLOCK */
#ifndef CLOCK_MONOTONIC
#define CLOCK_MONOTONIC 4
#endif

int clock_gettime(clockid_t clock_id, struct timespec *tp);

int clock_gettime(clockid_t clock_id, struct timespec *tp)
{
    if (!tp) {
        errno = EINVAL;
        return -1;
    }
    if (clock_id == CLOCK_REALTIME) {
        struct timeval tv;
        if (gettimeofday(&tv, 0) != 0) {
            return -1;
        }
        tp->tv_sec = tv.tv_sec;
        tp->tv_nsec = tv.tv_usec * 1000L;
        return 0;
    }
    if (clock_id == CLOCK_MONOTONIC) {
        const uint64_t us = aar_time_us();
        tp->tv_sec = (time_t)(us / 1000000u);
        tp->tv_nsec = (long)(us % 1000000u) * 1000L;
        return 0;
    }
    errno = EINVAL;
    return -1;
}
