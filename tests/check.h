/* Minimal test helpers for AAR test apps: CHECK prints and counts failures. */
#ifndef DOSBOX_X_AAR_CHECK_H
#define DOSBOX_X_AAR_CHECK_H

#include <stdio.h>

static int check_failures;

#define CHECK(cond, ...)                                                   \
    do {                                                                   \
        if (!(cond)) {                                                     \
            ++check_failures;                                              \
            printf("FAIL %s:%d: %s: ", __FILE__, __LINE__, #cond);         \
            printf(__VA_ARGS__);                                           \
            printf("\n");                                                  \
        }                                                                  \
    } while (0)

#define CHECK_DONE(name)                                                   \
    (printf("%s: %s (%d failure%s)\n", (name),                             \
            check_failures ? "FAILED" : "passed", check_failures,          \
            check_failures == 1 ? "" : "s"),                               \
     check_failures ? 1 : 0)

#endif
