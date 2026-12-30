/*
 * AmigaDOS paths for every path an Amiga image hands to the AAR file calls.
 *
 * The link wraps the C library calls that take a path (-Wl,--wrap=..., set
 * in CMakeLists.txt for Amiga images; _open and _stat are wrapped in
 * blockfs.c, which also handles BLOCK: paths), and each wrapper passes the
 * path through aarpc_amiga_path() (amigapath.c) before the AAR C library
 * sees it. platform/posix's own opendir, statvfs and chdir do the same.
 */
#include <errno.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/types.h>
#include <utime.h>

#include "amigapath.h"
#include "filecache.h"

#define AMIGA_PATH_MAX 256   /* AAR_PATH_MAX (255) and the NUL */

int __real__unlink(const char *path);
int __real__rename(const char *from, const char *to);
int __real_rename(const char *from, const char *to);
int __real__mkdir(const char *path, mode_t mode);
int __real_mkdir(const char *path, mode_t mode);
int __real_rmdir(const char *path);
int __real_truncate(const char *path, off_t length);
int __real_chmod(const char *path, mode_t mode);
int __real_utime(const char *path, const struct utimbuf *times);
int __real_utimes(const char *path, const struct timeval tv[2]);

int __wrap__unlink(const char *path);
int __wrap__rename(const char *from, const char *to);
int __wrap_rename(const char *from, const char *to);
int __wrap__mkdir(const char *path, mode_t mode);
int __wrap_mkdir(const char *path, mode_t mode);
int __wrap_rmdir(const char *path);
int __wrap_truncate(const char *path, off_t length);
int __wrap_chmod(const char *path, mode_t mode);
int __wrap_utime(const char *path, const struct utimbuf *times);
int __wrap_utimes(const char *path, const struct timeval tv[2]);

/* Converts path into buf; returns buf, or NULL with errno set. */
static const char *amiga(const char *path, char *buf)
{
    if (!path) {
        errno = EFAULT;
        return NULL;
    }
    if (aarpc_amiga_path(path, buf, AMIGA_PATH_MAX) != 0) {
        errno = ENAMETOOLONG;
        return NULL;
    }
    return buf;
}

#define ONE_PATH(call, ...)                                                \
    char buf[AMIGA_PATH_MAX];                                              \
    const char *p = amiga(path, buf);                                      \
    return p ? call(p, ##__VA_ARGS__) : -1

int __wrap__unlink(const char *path) { aarpc_fc_forget(); ONE_PATH(__real__unlink); }
int __wrap__mkdir(const char *path, mode_t mode) { aarpc_sc_forget(); ONE_PATH(__real__mkdir, mode); }
int __wrap_mkdir(const char *path, mode_t mode) { aarpc_sc_forget(); ONE_PATH(__real_mkdir, mode); }
int __wrap_rmdir(const char *path) { aarpc_sc_forget(); ONE_PATH(__real_rmdir); }
int __wrap_truncate(const char *path, off_t length) { aarpc_fc_forget(); ONE_PATH(__real_truncate, length); }
int __wrap_chmod(const char *path, mode_t mode) { aarpc_sc_forget(); ONE_PATH(__real_chmod, mode); }
int __wrap_utime(const char *path, const struct utimbuf *times) { aarpc_fc_sync(); aarpc_sc_forget(); ONE_PATH(__real_utime, times); }
int __wrap_utimes(const char *path, const struct timeval tv[2]) { aarpc_fc_sync(); aarpc_sc_forget(); ONE_PATH(__real_utimes, tv); }

int __wrap__rename(const char *from, const char *to)
{
    char a[AMIGA_PATH_MAX], b[AMIGA_PATH_MAX];
    const char *f = amiga(from, a), *t = f ? amiga(to, b) : NULL;
    aarpc_fc_forget();
    return t ? __real__rename(f, t) : -1;
}

int __wrap_rename(const char *from, const char *to)
{
    char a[AMIGA_PATH_MAX], b[AMIGA_PATH_MAX];
    const char *f = amiga(from, a), *t = f ? amiga(to, b) : NULL;
    aarpc_fc_forget();
    return t ? __real_rename(f, t) : -1;
}
