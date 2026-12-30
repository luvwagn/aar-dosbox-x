/*
 * A cache for files on Amiga drives. See filecache.h.
 *
 * Every AAR file call is a round trip to the Amiga: on an A3000's hard disk about
 * 3 ms, whatever the size, and 0.5 ms for each KB. DOS programs read a few
 * bytes here and there, so:
 *
 *  - the position is kept here. lseek costs nothing inside the part of the file
 *    known to exist; past that, and for SEEK_END, the Amiga is asked, as it
 *    may refuse a position after the end.
 *  - a file has up to WINDOWS stretches of read-ahead. A read that goes on where
 *    a window ends doubles what is read next, FIRST to MOST bytes; any
 *    other read starts a window of FIRST bytes, or of what was asked for.
 *    Large reads go straight to the caller's buffer, in one call.
 *  - small writes are put together, only where a caller asked for it.
 *
 * Writes go into the file's own windows too. Files are compared by the last part of
 * their path, case ignored: a write through one descriptor makes every other open
 * file of that name forget its windows. That is right for a file opened by two
 * different paths, and harmless for two files of one name. What a
 * program on the Amiga writes to a file while it is open here may be seen late.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "filecache.h"

#include <aar/app.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "aar_prof.h"

#define FILES 64
#define WINDOWS 4
#define FIRST 4096u
#define MOST 65536u
#define DIRECT 32768u           /* what is left of a read, from here on: no copy */
#define HELD 4096u              /* bytes of small writes put together */
#define TOTAL (4u << 20)        /* bytes of windows for all files */

int __real__close(int fd);
ssize_t __real__read(int fd, void *buf, size_t count);
ssize_t __real__write(int fd, const void *buf, size_t count);
off_t __real__lseek(int fd, off_t offset, int whence);
int __real__fstat(int fd, struct stat *st);

struct window {
    uint8_t *data;
    uint32_t room;          /* bytes at data */
    uint32_t count;         /* bytes held, 0: none */
    int64_t start;          /* their place in the file */
    int64_t next;           /* where a sequential read goes on, -1: nowhere */
    uint32_t ahead;         /* bytes the last trip asked for */
    uint32_t used;          /* clock of the last use */
};

struct file {
    int fd;                 /* -1: free */
    uint32_t name;          /* hash of the last part of the path */
    int append;
    int behind;             /* collect small writes */
    int wrote;              /* the file changed: closing it may set its date */
    int error;              /* errno of a held write that failed later, 0: none */
    int64_t pos;            /* the caller's position */
    int64_t real;           /* the descriptor's own, -1: not known */
    int64_t known;          /* the file has at least this many bytes */
    uint8_t *held;          /* HELD bytes, NULL until the first small write */
    int64_t held_start;
    uint32_t held_count;
    struct window w[WINDOWS];
};

static struct file files[FILES];
static int ready;
static uint32_t clock_, total;

static struct file *file_of(int fd)
{
    int i;

    if (fd < 0 || !ready)
        return NULL;
    for (i = 0; i < FILES; i++)
        if (files[i].fd == fd)
            return &files[i];
    return NULL;
}

static uint32_t name_hash(const char *path)
{
    const char *p, *last = path;
    uint32_t h = 2166136261u;

    for (p = path; *p; p++)
        if (*p == '/' || *p == ':' || *p == '\\')
            last = p + 1;
    for (; *last; last++) {
        /* Latin-1 letters too, as AmigaDOS ignores their case */
        uint8_t c = (uint8_t)*last;
        if ((c >= 'A' && c <= 'Z') || (c >= 0xC0 && c <= 0xDE && c != 0xD7))
            c += 32;
        h = (h ^ c) * 16777619u;
    }
    return h;
}

static void window_free(struct window *w)
{
    free(w->data);
    total -= w->room;
    w->data = NULL;
    w->room = 0;
    w->count = 0;
    w->next = -1;
}

static void forget(struct file *f)
{
    int i;

    for (i = 0; i < WINDOWS; i++) {
        f->w[i].count = 0;
        f->w[i].next = -1;
    }
    f->known = 0;
}

/* Room for size bytes at w, what it held is lost. 0: no memory. */
static int window_room(struct window *w, uint32_t size)
{
    int i, k;

    w->count = 0;
    if (w->room >= size)
        return 1;
    window_free(w);
    while (total + size > TOTAL) {
        struct window *old = NULL;
        for (i = 0; i < FILES; i++)
            for (k = 0; k < WINDOWS; k++) {
                struct window *o = &files[i].w[k];
                if (o != w && o->room && (!old || clock_ - o->used > clock_ - old->used))
                    old = o;
            }
        if (!old)
            return 0;
        window_free(old);
    }
    w->data = (uint8_t *)malloc(size);
    if (!w->data)
        return 0;
    w->room = size;
    total += size;
    return 1;
}

/* ---- What stat found ---------------------------------------------------- */

#define FOUND 32
#define FOUND_US 1000000u
#define FOUND_PATH 256

static struct {
    char path[FOUND_PATH];
    struct stat st;
    int missing;
    uint64_t when;
} found[FOUND];
static int found_count, found_next;

void aarpc_sc_forget(void)
{
    found_count = found_next = 0;
}

int aarpc_sc_find(const char *path, struct stat *st, int *rc)
{
    int i;

    for (i = 0; i < found_count; i++) {
        if (strcmp(found[i].path, path) != 0)
            continue;
        if (aar_time_us() - found[i].when >= FOUND_US)
            return 0;       /* aarpc_sc_add puts the new answer here */
        if (found[i].missing) {
            errno = ENOENT;
            *rc = -1;
        } else {
            *st = found[i].st;
            *rc = 0;
        }
        return 1;
    }
    return 0;
}

/* Call it right after stat: errno counts. */
void aarpc_sc_add(const char *path, const struct stat *st, int rc)
{
    int i;

    if ((rc != 0 && errno != ENOENT) || strlen(path) >= FOUND_PATH)
        return;
    for (i = 0; i < found_count && strcmp(found[i].path, path) != 0; i++) {
    }
    if (i == found_count) {
        if (found_count < FOUND) {
            found_count++;
        } else {
            i = found_next;
            found_next = (found_next + 1) % FOUND;
        }
        strcpy(found[i].path, path);
    }
    found[i].missing = rc != 0;
    if (rc == 0)
        found[i].st = *st;
    found[i].when = aar_time_us();
}

/* ---- The calls to the Amiga --------------------------------------------- */

static int64_t trip_seek(struct file *f, int64_t offset, int whence)
{
    const uint64_t t = aarprof_begin();
    const off_t r = __real__lseek(f->fd, (off_t)offset, whence);

    aarprof_end(AARPROF_F_SEEK, t);
    f->real = r < 0 ? -1 : (int64_t)r;
    return r;
}

static ssize_t trip_read(struct file *f, int64_t at, void *buf, size_t count)
{
    uint64_t t;
    ssize_t n;

    if (f->real != at && trip_seek(f, at, SEEK_SET) < 0)
        return -1;
    t = aarprof_begin();
    n = __real__read(f->fd, buf, count);
    aarprof_end(AARPROF_F_READ, t);
    if (n < 0) {
        f->real = -1;
        return n;
    }
    aarprof_add_bytes(AARPROF_F_READ, (uint64_t)n);
    f->real = at + n;
    if (n > 0 && f->known < f->real)
        f->known = f->real;
    return n;
}

static ssize_t trip_write(struct file *f, int64_t at, const void *buf, size_t count)
{
    uint64_t t;
    ssize_t n;

    aarpc_sc_forget();
    f->wrote = 1;
    if (!f->append && f->real != at && trip_seek(f, at, SEEK_SET) < 0)
        return -1;
    t = aarprof_begin();
    n = __real__write(f->fd, buf, count);
    aarprof_end(AARPROF_F_WRITE, t);
    if (n < 0 || f->append) {
        f->real = -1;
    } else {
        f->real = at + n;
        if (f->known < f->real)
            f->known = f->real;
    }
    if (n > 0)
        aarprof_add_bytes(AARPROF_F_WRITE, (uint64_t)n);
    return n;
}

/* ---- Held writes -------------------------------------------------------- */

static int flush(struct file *f)
{
    const uint32_t count = f->held_count;
    ssize_t n;

    if (!count)
        return 0;
    f->held_count = 0;
    n = trip_write(f, f->held_start, f->held, count);
    if (n == (ssize_t)count)
        return 0;
    f->error = n < 0 && errno ? errno : ENOSPC;
    forget(f);              /* the windows have what the file has not */
    f->real = -1;
    return -1;
}

/* The other descriptors of f's file: their writes reach the file; with changed
 * they also forget what they read. */
static void others(struct file *f, int changed)
{
    int i;

    for (i = 0; i < FILES; i++) {
        struct file *o = &files[i];
        if (o == f || o->fd < 0 || o->name != f->name)
            continue;
        flush(o);
        if (changed)
            forget(o);
    }
}

void aarpc_fc_sync(void)
{
    int i;

    for (i = 0; ready && i < FILES; i++)
        if (files[i].fd >= 0)
            flush(&files[i]);
}

void aarpc_fc_forget(void)
{
    int i;

    aarpc_fc_sync();
    aarpc_sc_forget();
    for (i = 0; ready && i < FILES; i++)
        if (files[i].fd >= 0)
            forget(&files[i]);
}

void aarpc_file_write_behind(int fd)
{
    static int at_exit;
    struct file *f = file_of(fd);

    if (!f || f->append)
        return;
    if (!at_exit) {
        if (atexit(aarpc_fc_sync) != 0)
            return;
        at_exit = 1;
    }
    f->behind = 1;
}

/* A held write that failed is told once, by the next call that can. */
static int told(struct file *f)
{
    if (!f->error)
        return 0;
    errno = f->error;
    f->error = 0;
    return -1;
}

int aarpc_file_flush(int fd)
{
    struct file *f = file_of(fd);

    if (!f)
        return 0;
    flush(f);
    return told(f);
}

/* ---- The system calls --------------------------------------------------- */

void aarpc_fc_opened(int fd, const char *path, int flags)
{
    int i;

    if (!ready) {
        for (i = 0; i < FILES; i++)
            files[i].fd = -1;
        ready = 1;
    }
    if (fd < 0 || !path)
        return;
    for (i = 0; i < FILES && files[i].fd >= 0; i++) {
    }
    if (i == FILES)
        return;             /* works all the same, without the cache */
    memset(&files[i], 0, sizeof files[i]);
    forget(&files[i]);
    files[i].fd = fd;
    files[i].name = name_hash(path);
    files[i].append = (flags & O_APPEND) != 0;
    if (files[i].append) {
        const int64_t p = trip_seek(&files[i], 0, SEEK_CUR);    /* the end */
        files[i].pos = p < 0 ? 0 : p;
    }
}

int aarpc_fc_close(int fd)
{
    struct file *f = file_of(fd);
    uint64_t t;
    int rc, i, late = 0;

    if (f) {
        flush(f);
        late = f->error;
        for (i = 0; i < WINDOWS; i++)
            window_free(&f->w[i]);
        free(f->held);
        f->held = NULL;
        f->fd = -1;
    }
    if (!f || f->wrote)
        aarpc_sc_forget();
    t = aarprof_begin();
    rc = __real__close(fd);
    aarprof_end(AARPROF_F_CLOSE, t);
    if (rc == 0 && late) {
        errno = late;
        rc = -1;
    }
    return rc;
}

ssize_t aarpc_fc_read(int fd, void *buf, size_t count)
{
    struct file *f = file_of(fd);
    uint8_t *out = (uint8_t *)buf;
    size_t done = 0;
    int i;

    if (!f || !buf) {
        const uint64_t t = aarprof_begin();
        const ssize_t n = __real__read(fd, buf, count);
        aarprof_end(AARPROF_F_READ, t);
        if (n > 0)
            aarprof_add_bytes(AARPROF_F_READ, (uint64_t)n);
        return n;
    }
    others(f, 0);
    while (done < count) {
        const size_t left = count - done;
        struct window *w = NULL, *old = &f->w[0];
        uint32_t ahead = FIRST, skip, need;
        ssize_t n;

        for (i = 0; i < WINDOWS; i++) {
            struct window *o = &f->w[i];
            if (o->count && f->pos >= o->start && f->pos < o->start + o->count) {
                w = o;
                break;
            }
        }
        if (w) {
            const uint32_t off = (uint32_t)(f->pos - w->start);
            size_t have = w->count - off;
            if (have > left)
                have = left;
            memcpy(out + done, w->data + off, have);
            w->used = ++clock_;
            f->pos += (int64_t)have;
            done += have;
            continue;
        }
        if (f->held_count)
            flush(f);
        for (i = 0; i < WINDOWS; i++) {
            struct window *o = &f->w[i];
            if (o->next == f->pos) {
                w = o;
                break;
            }
            if (clock_ - o->used > clock_ - old->used)
                old = o;
        }
        if (w && w->count && w->count < w->ahead) {
            /* the window ended at the end of the file: ask whether there is more
             * now, and keep the window for a program that starts again */
            n = trip_read(f, f->pos, out + done, left);
            if (n < 0)
                return done ? (ssize_t)done : -1;
            f->pos += n;
            done += (size_t)n;
            break;
        }
        if (w) {
            ahead = w->ahead >= MOST / 2 ? MOST : w->ahead * 2;
            if (ahead < FIRST)
                ahead = FIRST;
        } else {
            w = old;
        }
        w->used = ++clock_;
        if (left >= DIRECT) {
            n = trip_read(f, f->pos, out + done, left);
            if (n < 0)
                return done ? (ssize_t)done : -1;
            w->count = 0;
            w->ahead = MOST / 2;
            f->pos += n;
            done += (size_t)n;
            w->next = f->pos;
            break;                          /* all of it, or the end of the file */
        }
        /* whole 512 byte blocks, which AmigaDOS file systems read without a copy */
        skip = (uint32_t)(f->pos & 511);
        need = (uint32_t)((skip + left + 511) & ~511u);
        if (need < ahead)
            need = ahead;
        w->next = -1;
        if (!window_room(w, need)) {
            n = trip_read(f, f->pos, out + done, left);
            if (n < 0)
                return done ? (ssize_t)done : -1;
            f->pos += n;
            done += (size_t)n;
            break;
        }
        n = trip_read(f, f->pos - skip, w->data, need);
        if (n < 0) {
            /* perhaps a bad block further on: just what was asked for */
            n = trip_read(f, f->pos, out + done, left);
            if (n < 0)
                return done ? (ssize_t)done : -1;
            f->pos += n;
            done += (size_t)n;
            break;
        }
        w->start = f->pos - skip;
        w->count = (uint32_t)n;
        w->next = w->start + n;
        w->ahead = need;
        if ((size_t)n < need) {             /* the end of the file is in it */
            if ((uint32_t)n > skip) {
                size_t have = (size_t)n - skip;
                if (have > left)
                    have = left;
                memcpy(out + done, w->data + skip, have);
                f->pos += (int64_t)have;
                done += have;
            }
            break;
        }
    }
    return (ssize_t)done;
}

/* What a write puts into the file goes into f's windows too. */
static void update(struct file *f, int64_t at, const uint8_t *buf, size_t count)
{
    const int64_t end = at + (int64_t)count;
    int i;

    for (i = 0; i < WINDOWS; i++) {
        struct window *w = &f->w[i];
        const int64_t w_end = w->start + w->count;
        const int64_t from = at > w->start ? at : w->start;
        const int64_t to = end < w_end ? end : w_end;
        if (w->count && from < to)
            memcpy(w->data + (size_t)(from - w->start), buf + (size_t)(from - at), (size_t)(to - from));
    }
}

ssize_t aarpc_fc_write(int fd, const void *buf, size_t count)
{
    struct file *f = file_of(fd);
    ssize_t n;

    if (!f || !buf) {
        const uint64_t t = aarprof_begin();
        aarpc_sc_forget();
        n = __real__write(fd, buf, count);
        aarprof_end(AARPROF_F_WRITE, t);
        if (n > 0)
            aarprof_add_bytes(AARPROF_F_WRITE, (uint64_t)n);
        return n;
    }
    if (told(f))
        return -1;
    if (count == 0)
        return 0;
    others(f, 1);
    if (f->append) {
        forget(f);
        n = trip_write(f, 0, buf, count);
        if (n >= 0) {
            const int64_t p = trip_seek(f, 0, SEEK_CUR);
            if (p >= 0)
                f->pos = p;
        }
        return n;
    }
    if (f->behind && count < HELD) {
        if (f->held_count && (f->pos < f->held_start ||
                              f->pos > f->held_start + f->held_count ||
                              f->pos + (int64_t)count > f->held_start + HELD)) {
            flush(f);
            if (told(f))
                return -1;
        }
        if (!f->held)
            f->held = (uint8_t *)malloc(HELD);
        if (f->held) {
            uint32_t off;
            if (!f->held_count)
                f->held_start = f->pos;
            off = (uint32_t)(f->pos - f->held_start);
            memcpy(f->held + off, buf, count);
            if (f->held_count < off + count)
                f->held_count = off + (uint32_t)count;
            update(f, f->pos, (const uint8_t *)buf, count);
            f->pos += (int64_t)count;
            if (f->known < f->pos)
                f->known = f->pos;
            return (ssize_t)count;
        }
    }
    flush(f);
    if (told(f))
        return -1;
    n = trip_write(f, f->pos, buf, count);
    if (n < 0) {
        forget(f);          /* no telling what the file holds now */
        return n;
    }
    update(f, f->pos, (const uint8_t *)buf, (size_t)n);
    f->pos += n;
    return n;
}

off_t aarpc_fc_lseek(int fd, off_t offset, int whence)
{
    struct file *f = file_of(fd);
    int64_t to;

    if (!f) {
        const uint64_t t = aarprof_begin();
        const off_t r = __real__lseek(fd, offset, whence);
        aarprof_end(AARPROF_F_SEEK, t);
        return r;
    }
    if (whence != SEEK_END) {
        if (whence != SEEK_SET && whence != SEEK_CUR) {
            errno = EINVAL;
            return -1;
        }
        to = (whence == SEEK_CUR ? f->pos : 0) + (int64_t)offset;
        if (to < 0) {
            errno = EINVAL;
            return -1;
        }
        if (to <= f->known || to == f->pos) {
            f->pos = to;
            return (off_t)to;
        }
        offset = (off_t)to;
        whence = SEEK_SET;
    }
    /* the Amiga knows how long the file is, once it has every write */
    others(f, 0);
    flush(f);
    to = trip_seek(f, offset, whence);
    if (to < 0)
        return -1;
    f->pos = to;
    if (whence == SEEK_END && offset <= 0 && f->known < to)
        f->known = to;
    return (off_t)to;
}

int aarpc_fc_fstat(int fd, struct stat *st)
{
    struct file *f = file_of(fd);
    int64_t end;

    if (!f) {
        const uint64_t t = aarprof_begin();
        const int rc = __real__fstat(fd, st);
        aarprof_end(AARPROF_F_STAT, t);
        return rc;
    }
    /* As the AAR C library's _fstat, which knows only the size, without its two
     * seeks to find the position and to put it back. */
    others(f, 0);
    flush(f);
    end = trip_seek(f, 0, SEEK_END);
    if (end < 0)
        return -1;
    if (f->known < end)
        f->known = end;
    memset(st, 0, sizeof *st);
    st->st_mode = S_IFREG | 0644;
    st->st_blksize = 4096;
    st->st_size = (off_t)end;
    return 0;
}

int __real_ftruncate(int fd, off_t length);
int __wrap_ftruncate(int fd, off_t length);
int __wrap_ftruncate(int fd, off_t length)
{
    struct file *f = file_of(fd);
    int rc;

    if (f) {
        others(f, 1);
        flush(f);
        forget(f);
        /* where the call leaves the descriptor's position is not promised */
        if (f->real != f->pos)
            trip_seek(f, f->pos, SEEK_SET);
    }
    aarpc_sc_forget();
    rc = __real_ftruncate(fd, length);
    if (f)
        f->wrote = 1;
    if (f)
        f->real = -1;
    return rc;
}
