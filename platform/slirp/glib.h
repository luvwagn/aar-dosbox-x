/*
 * The few parts of GLib that libslirp uses (third_party/libslirp), so that
 * DOSBox-X for AAR needs no GLib. Not a general replacement: strings and
 * memory as libslirp calls them, no GError, no processes.
 */
#ifndef AARPC_MINI_GLIB_H
#define AARPC_MINI_GLIB_H

#include <assert.h>
#include <limits.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef char gchar;
typedef int gint;
typedef int gboolean;
typedef void *gpointer;
typedef size_t gsize;
typedef gchar **GStrv;

#define FALSE 0
#define TRUE 1

#define G_LITTLE_ENDIAN 1234
#define G_BIG_ENDIAN    4321
#define G_BYTE_ORDER    G_LITTLE_ENDIAN
#define GLIB_SIZEOF_VOID_P __SIZEOF_POINTER__   /* ip.h lays its headers out by this */

#define G_STATIC_ASSERT(e)  _Static_assert(e, #e)
#define G_N_ELEMENTS(a)     (sizeof(a) / sizeof((a)[0]))
#define G_UNLIKELY(e)       __builtin_expect(!!(e), 0)
#define G_LIKELY(e)         __builtin_expect(!!(e), 1)
#define G_GNUC_PRINTF(f, a) __attribute__((format(printf, f, a)))
#define GLIB_CHECK_VERSION(a, b, c) 1

void aarpc_slirp_log(const char *kind, const char *fmt, ...) G_GNUC_PRINTF(2, 3);
void aarpc_slirp_abort(const char *fmt, ...) __attribute__((noreturn)) G_GNUC_PRINTF(1, 2);
void *aarpc_slirp_alloc(size_t bytes);              /* zeroed; does not return without memory */
void *aarpc_slirp_realloc(void *p, size_t bytes);

#define g_debug(...)    ((void)0)
#define g_warning(...)  aarpc_slirp_log("warning", __VA_ARGS__)
#define g_critical(...) aarpc_slirp_log("critical", __VA_ARGS__)
#define g_error(...)    aarpc_slirp_abort(__VA_ARGS__)
#define g_assert(e)     do { if (!(e)) aarpc_slirp_abort("assertion failed: %s", #e); } while (0)
#define g_assert_not_reached() aarpc_slirp_abort("%s:%d reached", __FILE__, __LINE__)
#define g_warn_if_fail(e)      do { if (!(e)) g_warning("%s is false", #e); } while (0)
#define g_warn_if_reached()    g_warning("%s:%d reached", __FILE__, __LINE__)
#define g_return_if_fail(e)        do { if (!(e)) { g_critical("%s is false", #e); return; } } while (0)
#define g_return_val_if_fail(e, v) do { if (!(e)) { g_critical("%s is false", #e); return (v); } } while (0)

#define g_malloc(n)     aarpc_slirp_alloc(n)
#define g_malloc0(n)    aarpc_slirp_alloc(n)
#define g_realloc(p, n) aarpc_slirp_realloc(p, n)
#define g_new(t, n)     ((t *)aarpc_slirp_alloc(sizeof(t) * (n)))
#define g_new0(t, n)    ((t *)aarpc_slirp_alloc(sizeof(t) * (n)))
#define g_free(p)       free((void *)(p))

#define g_getenv(n)     getenv(n)
#define g_strerror(e)   strerror(e)
#define g_snprintf      snprintf
#define g_vsnprintf     vsnprintf

static inline char *g_strdup(const char *s)
{
    char *p;
    if (!s) {
        return NULL;
    }
    p = (char *)aarpc_slirp_alloc(strlen(s) + 1);
    return strcpy(p, s);
}

static inline gboolean g_str_has_prefix(const char *s, const char *prefix)
{
    return strncmp(s, prefix, strlen(prefix)) == 0;
}

static inline unsigned g_strv_length(GStrv v)
{
    unsigned n = 0;
    while (v[n]) {
        n++;
    }
    return n;
}

/* needle within the first len bytes of s (len < 0: all of it) */
static inline char *g_strstr_len(const char *s, ptrdiff_t len, const char *needle)
{
    const size_t n = strlen(needle);
    const char *p;
    if (len < 0) {
        return (char *)strstr(s, needle);
    }
    for (p = s; (size_t)(p - s) + n <= (size_t)len && *p; p++) {
        if (memcmp(p, needle, n) == 0) {
            return (char *)p;
        }
    }
    return NULL;
}

typedef struct { const char *key; unsigned value; } GDebugKey;
#define g_parse_debug_string(s, keys, n) ((void)(keys), 0u)

typedef struct { uint32_t state; } GRand;
GRand *g_rand_new(void);
#define g_rand_free(r) free(r)
static inline int32_t g_rand_int_range(GRand *r, int32_t begin, int32_t end) /* begin..end-1 */
{
    r->state ^= r->state << 13;     /* xorshift32 */
    r->state ^= r->state >> 17;
    r->state ^= r->state << 5;
    return begin + (int32_t)(r->state % (uint32_t)(end - begin));
}

typedef struct { char *str; size_t len, room; } GString;
GString *g_string_new(const char *init);
char *g_string_free(GString *s, gboolean free_segment);
void g_string_append_printf(GString *s, const char *fmt, ...) G_GNUC_PRINTF(2, 3);

#endif
