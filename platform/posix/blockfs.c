/*
 * AAR block stores as files, for Amiga images (DOSBox-X for AAR).
 *
 * A path "BLOCK:<name>" names the block store <name> (spec 8.11): on the
 * ZZ9000, the file <name> in AAR/BLOCK on the card's SD card, read and
 * written by the card itself, so the sectors never cross the Zorro bus. On
 * the host runner, the file <name> in its --block-dir. Such a path opens,
 * reads, writes, seeks and stats as a file of sector_count * sector_size
 * bytes, through the C library: so DOSBox-X's IMGMOUNT and BOOT take
 *
 *     IMGMOUNT C BLOCK:FD14FULL.IMG
 *     BOOT BLOCK:WIN98.IMG
 *
 * with no change to DOSBox-X. Every other path goes to the AAR file calls as
 * before. "BLOCK:" is written like an AmigaDOS device; AAR refuses paths
 * with a colon unless the launcher allows them, so it names nothing else.
 *
 * How: the link wraps the C library's system calls (-Wl,--wrap=_open and the
 * others, set in CMakeLists.txt for Amiga images). newlib's open, fopen,
 * stat, read, lseek and friends all end in them. Descriptors of block
 * stores start at BLOCKFS_FD_BASE, far above the AAR file ids.
 *
 * Bytes map to sectors here: whole sectors move straight between the store
 * and the caller's buffer, up to max_sectors at a time; a partial sector is
 * read, changed and written back. Opening for writing opens the store for
 * writing (exclusive, spec 8.11); a store the user protected, or one open
 * elsewhere for writing, then fails with EACCES or EBUSY, and DOSBox-X falls
 * back to a read-only mount. O_TRUNC and O_CREAT of a missing store are
 * refused: a store is made on the Amiga (zz9k-blockstore) or by copying a
 * file into AAR/BLOCK.
 *
 * Read-ahead: DOSBox-X reads disks one 512 byte sector at a time, whatever the
 * guest asked for, and every aar_block_read is a trip into the runtime. When a
 * read goes on where the last one ended, more than was asked for is read, up
 * to READ_AHEAD bytes, and the next reads are served from that. Reads that
 * jump about are passed on as they are. Writes go to the store at once and to
 * the copy; nobody else can write to a store that is open here (spec 8.11).
 *
 * Limits: newlib's off_t is 32 bits on A32, so stores of 2 GiB and more are
 * refused rather than read wrong.
 */
#include <aar/app.h>
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/types.h>

#include "aar_prof.h"
#include <unistd.h>

#include "amigapath.h"
#include "aar_prof.h"

#define BLOCKFS_PREFIX "BLOCK:"
#define BLOCKFS_PREFIX_LEN 6
#define BLOCKFS_FD_BASE 4000
#define BLOCKFS_MAX 8
#define BLOCKFS_MAX_SECTOR 4096u
#define READ_AHEAD_FIRST 4096u      /* bytes; doubles while the reads stay sequential */
#define READ_AHEAD 65536u

int __real__open(const char *path, int flags, ...);
int __real__close(int fd);
ssize_t __real__read(int fd, void *buf, size_t count);
ssize_t __real__write(int fd, const void *buf, size_t count);
off_t __real__lseek(int fd, off_t offset, int whence);
int __real__fstat(int fd, struct stat *st);
int __real__stat(const char *path, struct stat *st);
int __real__isatty(int fd);

int __wrap__open(const char *path, int flags, ...);
int __wrap__close(int fd);
ssize_t __wrap__read(int fd, void *buf, size_t count);
ssize_t __wrap__write(int fd, const void *buf, size_t count);
off_t __wrap__lseek(int fd, off_t offset, int whence);
int __wrap__fstat(int fd, struct stat *st);
int __wrap__stat(const char *path, struct stat *st);
int __wrap__isatty(int fd);

struct blockfs {
    int id;                 /* aar_block id, -1 when the slot is free */
    int writable;
    uint64_t pos;           /* byte position */
    uint64_t size;          /* bytes */
    uint32_t sector_size;
    uint32_t max_sectors;
    uint8_t *sector;        /* one sector for partial reads and writes */
    uint8_t *ahead;         /* READ_AHEAD bytes, NULL without the memory for it */
    uint64_t ahead_sector;  /* the sectors held in ahead */
    uint32_t ahead_count;   /* 0: none */
    uint32_t ahead_bytes;   /* how much to read ahead next time */
    uint64_t next_sector;   /* where a sequential read goes on */
};

static struct blockfs slots[BLOCKFS_MAX];
static int slots_ready;

static int fail(int rc)
{
    switch (rc) {
    case AAR_E_NOENT: errno = ENOENT; break;
    case AAR_E_ACCES: errno = EACCES; break;
    case AAR_E_BUSY: errno = EBUSY; break;
    case AAR_E_NOMEM: errno = ENOMEM; break;
    case AAR_E_INVAL: errno = EINVAL; break;
    case AAR_E_BADF: errno = EBADF; break;
    case AAR_E_NOSYS: errno = ENODEV; break;
    default: errno = EIO; break;
    }
    return -1;
}

static const char *store_name(const char *path)
{
    if (path && strncasecmp(path, BLOCKFS_PREFIX, BLOCKFS_PREFIX_LEN) == 0)
        return path + BLOCKFS_PREFIX_LEN;
    return NULL;
}

static struct blockfs *slot_of(int fd)
{
    if (fd < BLOCKFS_FD_BASE || fd >= BLOCKFS_FD_BASE + BLOCKFS_MAX)
        return NULL;
    if (slots[fd - BLOCKFS_FD_BASE].id < 0)
        return NULL;
    return &slots[fd - BLOCKFS_FD_BASE];
}

static int size_ok(const aar_block_info *info)
{
    const uint64_t bytes = info->sector_count * (uint64_t)info->sector_size;
    return info->sector_size >= 512u && info->sector_size <= BLOCKFS_MAX_SECTOR &&
           (info->sector_size & (info->sector_size - 1u)) == 0 &&
           bytes > 0 && bytes <= (uint64_t)INT32_MAX;
}

/* The store's record without opening it, so a stat does not take the
 * exclusive write open from anyone. */
static int find_store(const char *name, aar_block_info *out)
{
    aar_block_info list[32];
    uint32_t n = 0, i;
    int rc = aar_block_list(list, 32, &n);

    if (rc != AAR_OK && rc != AAR_E_NOSPC)
        return rc;
    if (n > 32)
        n = 32;
    for (i = 0; i < n; i++) {
        if (strcasecmp(list[i].name, name) == 0) {
            *out = list[i];
            return AAR_OK;
        }
    }
    return AAR_E_NOENT;
}

static void fill_stat(struct stat *st, const aar_block_info *info, int writable)
{
    memset(st, 0, sizeof *st);
    st->st_mode = S_IFREG | S_IRUSR | S_IRGRP | S_IROTH |
                  (writable ? S_IWUSR : 0);
    st->st_nlink = 1;
    st->st_size = (off_t)(info->sector_count * info->sector_size);
    st->st_blksize = (blksize_t)info->sector_size;
    st->st_blocks = (blkcnt_t)(info->sector_count * info->sector_size / 512u);
}

int __wrap__open(const char *path, int flags, ...)
{
    const char *name = store_name(path);
    aar_block_info info;
    int i, id, rw;

    if (!name) {
        va_list ap;
        int mode;
        char buf[256];
        va_start(ap, flags);
        mode = va_arg(ap, int);  /* newlib always passes the mode */
        va_end(ap);
        if (path && aarpc_amiga_path(path, buf, sizeof buf) != 0) {
            errno = ENAMETOOLONG;
            return -1;
        }
        {
            const uint64_t t = aarprof_begin();
            const int rc = __real__open(path ? buf : path, flags, mode);  /* AmigaDOS path (pathwrap.c) */
            aarprof_end(AARPROF_F_OPEN, t);
            return rc;
        }
    }
    if (!slots_ready) {
        for (i = 0; i < BLOCKFS_MAX; i++)
            slots[i].id = -1;
        slots_ready = 1;
    }
    if (flags & O_TRUNC) {
        errno = EACCES;            /* a store keeps its size and contents */
        return -1;
    }
    rw = (flags & O_ACCMODE) != O_RDONLY;
    for (i = 0; i < BLOCKFS_MAX && slots[i].id >= 0; i++) {
    }
    if (i == BLOCKFS_MAX) {
        errno = EMFILE;
        return -1;
    }
    memset(&info, 0, sizeof info);
    id = aar_block_open(name, rw ? (AAR_BLOCK_READ | AAR_BLOCK_WRITE) : AAR_BLOCK_READ, &info);
    if (id < 0)
        return fail(id);
    if (!size_ok(&info)) {
        aar_block_close(id);
        errno = EFBIG;
        return -1;
    }
    slots[i].sector = (uint8_t *)malloc(info.sector_size);
    if (!slots[i].sector) {
        aar_block_close(id);
        errno = ENOMEM;
        return -1;
    }
    slots[i].ahead = (uint8_t *)malloc(READ_AHEAD);  /* without it: no read-ahead */
    slots[i].ahead_count = 0;
    slots[i].ahead_bytes = 0;
    slots[i].next_sector = UINT64_MAX;
    slots[i].id = id;
    slots[i].writable = rw;
    slots[i].pos = 0;
    slots[i].size = info.sector_count * (uint64_t)info.sector_size;
    slots[i].sector_size = info.sector_size;
    slots[i].max_sectors = info.max_sectors ? info.max_sectors : 1u;
    return BLOCKFS_FD_BASE + i;
}

int __wrap__close(int fd)
{
    struct blockfs *b = slot_of(fd);
    int rc;

    if (!b) {
        const uint64_t t = aarprof_begin();
        rc = __real__close(fd);
        aarprof_end(AARPROF_F_CLOSE, t);
        return rc;
    }
    rc = aar_block_close(b->id);   /* flushes first */
    free(b->sector);
    b->sector = NULL;
    free(b->ahead);
    b->ahead = NULL;
    b->id = -1;
    return rc == AAR_OK ? 0 : fail(rc);
}

extern uint64_t aarpc_block_us, aarpc_block_bytes; /* for -aarremote (aar_codecache.c) */

/* Reads up to count whole sectors to buf, from the read-ahead where it can.
 * *got: the sectors read, at least 1 when this returns AAR_OK. */
static int read_sectors(struct blockfs *b, uint64_t sector, uint32_t count,
                        uint8_t *buf, uint32_t *got)
{
    const uint32_t ss = b->sector_size;
    const uint64_t total = b->size / ss;
    uint32_t want = 0;
    int rc;

    if (sector == b->next_sector) {
        b->ahead_bytes = b->ahead_bytes ? b->ahead_bytes * 2u : READ_AHEAD_FIRST;
        if (b->ahead_bytes > READ_AHEAD)
            b->ahead_bytes = READ_AHEAD;
        want = b->ahead_bytes / ss;
        if (want > b->max_sectors)
            want = b->max_sectors;
        if (want > total - sector)
            want = (uint32_t)(total - sector);
    }
    if (b->ahead_count && sector >= b->ahead_sector &&
        sector - b->ahead_sector < b->ahead_count) {
        const uint32_t skip = (uint32_t)(sector - b->ahead_sector);
        if (count > b->ahead_count - skip)
            count = b->ahead_count - skip;
        memcpy(buf, b->ahead + (size_t)skip * ss, (size_t)count * ss);
        if (want)
            b->ahead_bytes /= 2u;   /* it grows with trips to the store, not with hits */
        b->next_sector = sector + count;
        *got = count;
        return AAR_OK;
    }
    if (b->ahead && want > count) {
        b->ahead_count = 0;
        if (aar_block_read(b->id, sector, want, b->ahead) == AAR_OK) {
            b->ahead_sector = sector;
            b->ahead_count = want;
            memcpy(buf, b->ahead, (size_t)count * ss);
            b->next_sector = sector + count;
            *got = count;
            return AAR_OK;
        }
        /* perhaps a bad sector further on: read what was asked for */
    }
    if (!want)
        b->ahead_bytes = 0;
    rc = aar_block_read(b->id, sector, count, buf);
    b->next_sector = rc == AAR_OK ? sector + count : UINT64_MAX;
    *got = count;
    return rc;
}

/* Writes count whole sectors to the store and to the read-ahead's copy. */
static int write_sectors(struct blockfs *b, uint64_t sector, uint32_t count, const uint8_t *buf)
{
    const uint32_t ss = b->sector_size;
    const int rc = aar_block_write(b->id, sector, count, buf);
    const uint64_t end = sector + count, ahead_end = b->ahead_sector + b->ahead_count;

    if (b->ahead_count && sector < ahead_end && end > b->ahead_sector) {
        if (rc == AAR_OK) {
            const uint64_t from = sector > b->ahead_sector ? sector : b->ahead_sector;
            const uint64_t to = end < ahead_end ? end : ahead_end;
            memcpy(b->ahead + (size_t)(from - b->ahead_sector) * ss,
                   buf + (size_t)(from - sector) * ss, (size_t)(to - from) * ss);
        } else {
            b->ahead_count = 0;     /* no telling what the store holds now */
        }
    }
    return rc;
}

/* Moves len bytes at b->pos; write != 0 writes from buf, else reads into it. */
static ssize_t transfer(struct blockfs *b, uint8_t *buf, size_t len, int write)
{
    const uint32_t ss = b->sector_size;
    size_t done = 0;
    int rc;
    uint64_t t0;

    if (b->pos >= b->size)
        return 0;
    if (len > b->size - b->pos)
        len = (size_t)(b->size - b->pos);
    t0 = aar_time_us();
    while (done < len) {
        const uint64_t sector = b->pos / ss;
        const uint32_t off = (uint32_t)(b->pos % ss);
        size_t n;

        if (off == 0 && len - done >= ss) {
            /* whole sectors, straight to or from the caller's buffer */
            uint64_t count = (len - done) / ss;
            if (count > b->max_sectors)
                count = b->max_sectors;
            uint32_t moved = (uint32_t)count;
            rc = write ? write_sectors(b, sector, moved, buf + done)
                       : read_sectors(b, sector, moved, buf + done, &moved);
            n = (size_t)moved * ss;
        } else {
            /* part of one sector: read it, change it, write it back */
            n = ss - off;
            if (n > len - done)
                n = len - done;
            uint32_t got;
            rc = read_sectors(b, sector, 1, b->sector, &got);
            if (rc == AAR_OK) {
                if (write) {
                    memcpy(b->sector + off, buf + done, n);
                    rc = write_sectors(b, sector, 1, b->sector);
                } else {
                    memcpy(buf + done, b->sector + off, n);
                }
            }
        }
        if (rc != AAR_OK) {
            if (done > 0)
                break;              /* report what moved */
            return fail(rc);
        }
        done += n;
        b->pos += n;
    }
    aarpc_block_us += aar_time_us() - t0;
    aarpc_block_bytes += done;
    return (ssize_t)done;
}

ssize_t __wrap__read(int fd, void *buf, size_t count)
{
    struct blockfs *b = slot_of(fd);

    if (!b) {
        const uint64_t t = aarprof_begin();
        const ssize_t n = __real__read(fd, buf, count);
        aarprof_end(AARPROF_F_READ, t);
        if (n > 0)
            aarprof_add_bytes(AARPROF_F_READ, (uint64_t)n);
        return n;
    }
    return transfer(b, (uint8_t *)buf, count, 0);
}

ssize_t __wrap__write(int fd, const void *buf, size_t count)
{
    struct blockfs *b = slot_of(fd);

    if (!b) {
        const uint64_t t = aarprof_begin();
        const ssize_t n = __real__write(fd, buf, count);
        aarprof_end(AARPROF_F_WRITE, t);
        if (n > 0)
            aarprof_add_bytes(AARPROF_F_WRITE, (uint64_t)n);
        return n;
    }
    if (!b->writable) {
        errno = EBADF;
        return -1;
    }
    if (b->pos >= b->size && count > 0) {
        errno = ENOSPC;             /* a store does not grow */
        return -1;
    }
    return transfer(b, (uint8_t *)buf, count, 1);
}

off_t __wrap__lseek(int fd, off_t offset, int whence)
{
    struct blockfs *b = slot_of(fd);
    int64_t base, pos;

    if (!b) {
        const uint64_t t = aarprof_begin();
        const off_t r = __real__lseek(fd, offset, whence);
        aarprof_end(AARPROF_F_SEEK, t);
        return r;
    }
    switch (whence) {
    case SEEK_SET: base = 0; break;
    case SEEK_CUR: base = (int64_t)b->pos; break;
    case SEEK_END: base = (int64_t)b->size; break;
    default: errno = EINVAL; return -1;
    }
    pos = base + (int64_t)offset;
    if (pos < 0) {
        errno = EINVAL;
        return -1;
    }
    b->pos = (uint64_t)pos;
    return (off_t)pos;
}

int __wrap__fstat(int fd, struct stat *st)
{
    struct blockfs *b = slot_of(fd);
    aar_block_info info;

    if (!b) {
        const uint64_t t = aarprof_begin();
        const int rc = __real__fstat(fd, st);
        aarprof_end(AARPROF_F_STAT, t);
        return rc;
    }
    memset(&info, 0, sizeof info);
    info.sector_size = b->sector_size;
    info.sector_count = b->size / b->sector_size;
    fill_stat(st, &info, b->writable);
    return 0;
}

int __wrap__stat(const char *path, struct stat *st)
{
    const char *name = store_name(path);
    aar_block_info info;
    int rc;

    if (!name) {
        char buf[256];
        if (path && aarpc_amiga_path(path, buf, sizeof buf) != 0) {
            errno = ENAMETOOLONG;
            return -1;
        }
        {
            const uint64_t t = aarprof_begin();
            rc = __real__stat(path ? buf : path, st);
            aarprof_end(AARPROF_F_STAT, t);
            return rc;
        }
    }
    rc = find_store(name, &info);
    if (rc != AAR_OK)
        return fail(rc);
    if (!size_ok(&info)) {
        errno = EFBIG;
        return -1;
    }
    fill_stat(st, &info, !(info.flags & AAR_BLOCKF_READONLY));
    return 0;
}

int __wrap__isatty(int fd)
{
    if (slot_of(fd))
        return 0;
    return __real__isatty(fd);
}
