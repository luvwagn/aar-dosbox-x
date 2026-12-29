/*
 * DOSBox-X build configuration for AAR.
 *
 * Takes the place of the config.h that DOSBox-X's configure script writes.
 * It started from a configure run on Linux with
 *   --enable-sdl2 --disable-sdlnet --disable-x11 --disable-opengl
 *   --disable-freetype --disable-printer --disable-xbrz --disable-mt32
 *   --disable-dynamic-x86 --disable-fpu-x86 --disable-fpu-x64
 *   --disable-monitor --disable-screenshots
 *   --disable-libfluidsynth --disable-gamelink --disable-alsa-midi
 * and then dropped everything that names a host OS or a host library, so
 * the host runner build and the Amiga build take the same code paths.
 */

/* ---- AAR */
#define C_AAR 1

/* ---- CPU: the portable recompiler (dynrec) with its backend for the host */
#define C_DYNREC 1
#define C_FPU 1
#if defined(__x86_64__) || defined(_M_X64)
#define C_TARGETCPU X86_64
#define C_UNALIGNED_MEMORY 1
#elif defined(__aarch64__)
#define C_TARGETCPU ARMV8LE
#elif defined(__arm__)
#define C_TARGETCPU ARMV7LE
#else
#error "no DOSBox-X recompiler backend for this CPU"
#endif

/* ---- Compiler */
#define C_ATTRIBUTE_ALWAYS_INLINE 1
#define C_HAS_ATTRIBUTE 1
#define C_HAS_BUILTIN_EXPECT 1

/* ---- SDL: sdl-aar */
#define C_SDL2 1
/* platform/aar_main.cpp is the entry point: SDL must not rename main(). */
#define SDL_MAIN_HANDLED 1
/* No native menus on AAR: DOSBox-X draws its menu bar with SDL. */
#define C_FORCE_MENU_SDLDRAW 1
#if defined(_WIN32)
/* Windows host runner only: DOSBox-X's Windows code reads Windows window
 * messages from SDL_syswm.h, which declares them only for SDL's Windows
 * driver. sdl-aar never sends such messages; this only lets that code compile. */
#define SDL_VIDEO_DRIVER_WINDOWS 1
#endif

/* ---- libpng, the bundled copy's reading half (cmake/dosbox-x.cmake): the
 * startup logo. No C_SSHOT: screenshots would need the writing half. */
#define C_LIBPNG 1

/* ---- C library */
#define HAVE_INTTYPES_H 1
#define HAVE_STDINT_H 1
#define HAVE_STDIO_H 1
#define HAVE_STDLIB_H 1
#define HAVE_STRINGS_H 1
#define HAVE_STRING_H 1
#define HAVE_SYS_STAT_H 1
#define HAVE_SYS_TYPES_H 1
#define HAVE_UNISTD_H 1
#define DIRENT_HAS_D_TYPE 1
#define STDC_HEADERS 1

/* ---- Package */
#define PACKAGE "dosbox-x"
#define PACKAGE_BUGREPORT "https://github.com/joncampbell123/dosbox-x/issues"
#define PACKAGE_NAME "dosbox-x"
#define PACKAGE_STRING "dosbox-x 2026.12.01"
#define PACKAGE_TARNAME "dosbox-x"
#define PACKAGE_URL "https://dosbox-x.com"
#define PACKAGE_VERSION "2026.12.01"
#define VERSION "2026.12.01"

/* ---- The rest is the same as configure's template */
#if C_ATTRIBUTE_ALWAYS_INLINE
#define INLINE inline __attribute__((always_inline))
#else
#define INLINE inline
#endif

#define DB_FASTCALL

#if C_HAS_ATTRIBUTE
#define GCC_ATTRIBUTE(x) __attribute__ ((x))
#else
#define GCC_ATTRIBUTE(x) /* attribute not supported */
#endif

#if C_HAS_BUILTIN_EXPECT
#define GCC_UNLIKELY(x) __builtin_expect((x),0)
#define GCC_LIKELY(x) __builtin_expect((x),1)
#else
#define GCC_UNLIKELY(x) (x)
#define GCC_LIKELY(x) (x)
#endif

#if !defined(FLUIDINC)
#ifdef __cplusplus
#include <cstdint>
#else
#include <stdint.h>
#endif
typedef uintptr_t Bitu;
typedef intptr_t Bits;
#endif

#define HAS_CDIRECTLPT 0

