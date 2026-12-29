/* The functions behind glib.h of this directory. */
#include "glib.h"
#include <time.h>

void aarpc_slirp_log(const char *kind, const char *fmt, ...)
{
    va_list ap;
    fprintf(stderr, "slirp %s: ", kind);
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
}

void aarpc_slirp_abort(const char *fmt, ...)
{
    va_list ap;
    fputs("slirp: ", stderr);
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
    abort();
}

void *aarpc_slirp_alloc(size_t bytes)
{
    void *p = calloc(1, bytes ? bytes : 1);
    if (!p) {
        aarpc_slirp_abort("no memory for %lu bytes", (unsigned long)bytes);
    }
    return p;
}

void *aarpc_slirp_realloc(void *p, size_t bytes)
{
    p = realloc(p, bytes ? bytes : 1);
    if (!p) {
        aarpc_slirp_abort("no memory for %lu bytes", (unsigned long)bytes);
    }
    return p;
}

GRand *g_rand_new(void)
{
    GRand *r = g_new(GRand, 1);
    r->state = ((uint32_t)time(NULL) * 2654435761u) ^ (uint32_t)(uintptr_t)r;
    if (!r->state) {
        r->state = 1;
    }
    return r;
}

GString *g_string_new(const char *init)
{
    GString *s = g_new(GString, 1);
    s->str = g_strdup(init ? init : "");
    s->len = strlen(s->str);
    s->room = s->len + 1;
    return s;
}

char *g_string_free(GString *s, gboolean free_segment)
{
    char *str = s->str;
    free(s);
    if (free_segment) {
        free(str);
        str = NULL;
    }
    return str;
}

void g_string_append_printf(GString *s, const char *fmt, ...)
{
    va_list ap, ap2;
    int n;
    va_start(ap, fmt);
    va_copy(ap2, ap);
    n = vsnprintf(NULL, 0, fmt, ap2);
    va_end(ap2);
    if (n > 0) {
        if (s->len + (size_t)n + 1 > s->room) {
            s->room = (s->len + (size_t)n + 1) * 2;
            s->str = (char *)aarpc_slirp_realloc(s->str, s->room);
        }
        vsnprintf(s->str + s->len, s->room - s->len, fmt, ap);
        s->len += (size_t)n;
    }
    va_end(ap);
}
