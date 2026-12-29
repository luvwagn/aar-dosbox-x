/*
 * SDL 2 configuration for AAR (Amiga ARM Runtime) apps.
 *
 * This file replaces SDL's own include/SDL_config.h: the build puts
 * sdl-aar/include ahead of upstream/SDL/include, for SDL itself and for
 * every program compiled against it. Upstream SDL is not modified.
 *
 * The same configuration serves the ZZ9000 (A32), A64 platforms and the
 * AAR host runner on a PC. AAR has no threads, no dynamic loading and no
 * OS services beyond the aar_* API, so everything else is disabled.
 */
#ifndef SDL_config_h_
#define SDL_config_h_

#include "SDL_platform.h"

#define SDL_AAR 1

/* AAR's bare-metal ARM ABI uses the toolchain default of minimal-size
 * enums (__ARM_SIZEOF_MINIMAL_ENUM 1), like SDL's 3DS port. SDL asserts
 * int-sized enums to keep its binary interface stable across separately
 * built programs; here SDL and the app are always compiled together with
 * the same flags, so its compile-time checks are switched off. */
#if defined(__ARM_SIZEOF_MINIMAL_ENUM) && __ARM_SIZEOF_MINIMAL_ENUM != 4
#define SDL_COMPILE_TIME_ASSERT(name, x)
#endif

/* ---- C library: AAR apps link newlib on the target, the host libc on a PC */
#define HAVE_LIBC 1
#define STDC_HEADERS 1
#define HAVE_STDARG_H 1
#define HAVE_STDDEF_H 1
#define HAVE_STDINT_H 1
#define HAVE_STDIO_H 1
#define HAVE_STDLIB_H 1
#define HAVE_STRING_H 1
#define HAVE_INTTYPES_H 1
#define HAVE_LIMITS_H 1
#define HAVE_CTYPE_H 1
#define HAVE_MATH_H 1
#define HAVE_FLOAT_H 1
#define HAVE_MALLOC 1
#define HAVE_CALLOC 1
#define HAVE_REALLOC 1
#define HAVE_FREE 1
/* No HAVE_GETENV: SDL keeps a private environment (sdl-aar/src/stdlib), so
 * hints such as SDL_VIDEODRIVER that the host runner sets in the process
 * environment for its own SDL cannot steer this one, on any platform. */
#define HAVE_QSORT 1
#define HAVE_ABS 1
#define HAVE_MEMSET 1
#define HAVE_MEMCPY 1
#define HAVE_MEMMOVE 1
#define HAVE_MEMCMP 1
#define HAVE_STRLEN 1
#define HAVE_STRCHR 1
#define HAVE_STRRCHR 1
#define HAVE_STRSTR 1
#define HAVE_STRTOL 1
#define HAVE_STRTOUL 1
#define HAVE_STRTOD 1
#define HAVE_ATOI 1
#define HAVE_ATOF 1
#define HAVE_STRCMP 1
#define HAVE_STRNCMP 1
#define HAVE_VSNPRINTF 1
#define HAVE_ACOS 1
#define HAVE_ACOSF 1
#define HAVE_ASIN 1
#define HAVE_ASINF 1
#define HAVE_ATAN 1
#define HAVE_ATANF 1
#define HAVE_ATAN2 1
#define HAVE_ATAN2F 1
#define HAVE_CEIL 1
#define HAVE_CEILF 1
#define HAVE_COPYSIGN 1
#define HAVE_COPYSIGNF 1
#define HAVE_COS 1
#define HAVE_COSF 1
#define HAVE_EXP 1
#define HAVE_EXPF 1
#define HAVE_FABS 1
#define HAVE_FABSF 1
#define HAVE_FLOOR 1
#define HAVE_FLOORF 1
#define HAVE_FMOD 1
#define HAVE_FMODF 1
#define HAVE_LOG 1
#define HAVE_LOGF 1
#define HAVE_LOG10 1
#define HAVE_LOG10F 1
#define HAVE_POW 1
#define HAVE_POWF 1
#define HAVE_SCALBN 1
#define HAVE_SCALBNF 1
#define HAVE_SIN 1
#define HAVE_SINF 1
#define HAVE_SQRT 1
#define HAVE_SQRTF 1
#define HAVE_TAN 1
#define HAVE_TANF 1
#define HAVE_TRUNC 1
#define HAVE_TRUNCF 1
#define HAVE_ROUND 1
#define HAVE_ROUNDF 1
#define HAVE_LROUND 1
#define HAVE_LROUNDF 1

/* ---- No dynamic API: it needs dlopen, and AAR has none. Declaring that
 * the dynamic API needs dlopen, without HAVE_DLOPEN, switches it off. */
#ifndef DYNAPI_NEEDS_DLOPEN
#define DYNAPI_NEEDS_DLOPEN 1
#endif

/* ---- Subsystems AAR cannot provide */
#define SDL_THREADS_DISABLED 1   /* generic stubs: mutexes are no-ops */
#define SDL_LOADSO_DISABLED 1
#define SDL_HAPTIC_DISABLED 1
#define SDL_HIDAPI_DISABLED 1
#define SDL_SENSOR_DISABLED 1
#define SDL_POWER_DISABLED 1
#define SDL_RENDER_DISABLED 1    /* DOSBox-X draws into the window surface */
#define SDL_JOYSTICK_DISABLED 1  /* an AAR joystick driver comes later */
#define SDL_FILESYSTEM_DUMMY 1

/* ---- Drivers. SDL selects its built-in "dummy" slots; sdl-aar provides
 * the code behind them, so SDL's driver tables need no change. */
#define SDL_VIDEO_DRIVER_DUMMY 1 /* sdl-aar/src/video/aar */
#define SDL_AUDIO_DRIVER_DUMMY 1 /* sdl-aar/src/audio/aar */
#define SDL_TIMER_AAR 1          /* sdl-aar/src/timer/aar */

#endif /* SDL_config_h_ */
