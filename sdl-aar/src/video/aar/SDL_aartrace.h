/*
 * AARSDL_TRACE=1 in the environment prints display opens, window updates,
 * event polls and events to stderr. Off by default; costs one getenv per
 * call site.
 */
#ifndef SDL_aartrace_h_
#define SDL_aartrace_h_

#include <stdio.h>
#include <stdlib.h>

#define AARSDL_TRACE(...)                                                  \
    do {                                                                   \
        static int trace_on_ = -1;                                         \
        if (trace_on_ < 0) {                                               \
            trace_on_ = getenv("AARSDL_TRACE") != NULL;                    \
        }                                                                  \
        if (trace_on_) {                                                   \
            fprintf(stderr, "AARSDL " __VA_ARGS__);                        \
        }                                                                  \
    } while (0)

#endif
