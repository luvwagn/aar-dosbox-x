/*
 * POSIX-style paths to AmigaDOS paths, for AAR file calls (Amiga images).
 *
 * DOSBox-X builds host paths the POSIX way: "dir/./file", "a/../b", a
 * trailing "/", and "/" + name after a getcwd() that, on AAR, is the root
 * "". AmigaDOS reads several of those differently: "." is a name, not the
 * current directory; a leading "/" or "//" means the parent; and AAR refuses
 * any path that leaves its root. So every path an Amiga image hands to the
 * AAR file calls goes through here first:
 *
 *   - "VOL:rest" (a volume or assign, which the launcher must allow with
 *     its ABS option) keeps "VOL:" and has the rest cleaned as below;
 *   - otherwise leading "/" are dropped: the path is relative to the AAR
 *     root, the only "absolute" there is;
 *   - empty and "." components are dropped, ".." removes the component
 *     before it, and a ".." with nothing left to remove becomes a leading
 *     "/" (AmigaDOS for the parent), which AAR then refuses as leaving the
 *     root, the error the caller should see;
 *   - components are joined with "/", with no trailing "/"; "" is the root
 *     (AmigaDOS: the current directory).
 *
 * "BLOCK:<name>" (blockfs.c) passes unchanged, as a volume prefix does.
 */
#include "amigapath.h"

#include <string.h>

int aarpc_amiga_path(const char *in, char *out, size_t outsz)
{
    const char *colon, *p;
    size_t len = 0, ups = 0, prefix = 0, i;
    size_t starts[128];   /* where each kept component begins in out */
    size_t n = 0;

    if (!in || !out || outsz == 0)
        return -1;
    colon = strchr(in, ':');
    if (colon) {
        prefix = (size_t)(colon - in) + 1;
        if (prefix >= outsz)
            return -1;
        memcpy(out, in, prefix);
        len = prefix;
        p = colon + 1;
    } else {
        p = in;
    }

    /* ups go first ("/" each); remember where they end */
    while (*p) {
        const char *e = strchr(p, '/');
        size_t clen = e ? (size_t)(e - p) : strlen(p);

        if (clen == 0 || (clen == 1 && p[0] == '.')) {
            /* nothing */
        } else if (clen == 2 && p[0] == '.' && p[1] == '.') {
            if (n > 0) {
                len = starts[--n];
                if (n > 0)
                    len--;          /* the "/" before it */
                else
                    len = prefix + ups;
            } else if (!colon) {
                /* leaves the root: an AmigaDOS parent step, refused later */
                if (len + 1 >= outsz)
                    return -1;
                memmove(out + prefix + ups + 1, out + prefix + ups, len - prefix - ups);
                out[prefix + ups] = '/';
                ups++;
                len++;
            }
        } else {
            if (n >= sizeof starts / sizeof starts[0])
                return -1;
            if (n > 0) {
                if (len + 1 >= outsz)
                    return -1;
                out[len++] = '/';
            }
            starts[n++] = len;
            if (len + clen >= outsz)
                return -1;
            memcpy(out + len, p, clen);
            len += clen;
        }
        p += clen;
        if (*p == '/')
            p++;
    }
    (void)i;
    out[len] = '\0';
    return 0;
}
