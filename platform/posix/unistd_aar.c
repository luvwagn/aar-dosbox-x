/*
 * POSIX calls DOSBox-X links that the AAR C library lacks (Amiga builds
 * only). Each one does what AAR allows and no more:
 *
 *  - The working directory is always the AAR root (the directory the client
 *    resolves relative paths under). getcwd() reports it as "", which is
 *    also how AmigaDOS writes the current directory; chdir() accepts the
 *    root and refuses anything else with ENOTSUP. A real working directory
 *    needs every file call to honour it and belongs with the path layer
 *    (milestone M4).
 *  - realpath() and dirname() work on the text alone: AAR has no links for
 *    an app to resolve.
 *  - No processes: execlp() fails. No locks between apps: flock() succeeds.
 *  - usleep() is aar_sleep_us().
 */
#define _DEFAULT_SOURCE 1

#include <aar/app.h>
#include <errno.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>

#include "amigapath.h"

int chdir(const char *path);
char *getcwd(char *buf, size_t size);
char *realpath(const char *path, char *resolved);
char *dirname(char *path);
int execlp(const char *file, const char *arg, ...);
int usleep(useconds_t us);
int gethostname(char *name, size_t len);
int futimens(int fd, const struct timespec times[2]);
int flock(int fd, int operation);
int fchmod(int fd, mode_t mode);

static int is_root(const char *path)
{
    char amiga[256];
    return path && aarpc_amiga_path(path, amiga, sizeof amiga) == 0 && amiga[0] == '\0';
}

int chdir(const char *path)
{
    if (!path) {
        errno = EFAULT;
        return -1;
    }
    if (is_root(path)) {
        return 0;
    }
    errno = ENOTSUP;
    return -1;
}

char *getcwd(char *buf, size_t size)
{
    if (!buf) {
        return (char *)calloc(1, size ? size : 1);
    }
    if (size < 1) {
        errno = ERANGE;
        return NULL;
    }
    buf[0] = '\0';
    return buf;
}

char *realpath(const char *path, char *resolved)
{
    size_t n;

    if (!path) {
        errno = EINVAL;
        return NULL;
    }
    n = strlen(path);
    if (n > AAR_PATH_MAX) {
        errno = ENAMETOOLONG;
        return NULL;
    }
    if (!resolved) {
        resolved = (char *)malloc(n + 1);
        if (!resolved) {
            errno = ENOMEM;
            return NULL;
        }
    }
    memcpy(resolved, path, n + 1);
    return resolved;
}

char *dirname(char *path)
{
    static char root[] = "";
    char *slash;

    if (!path || !*path) {
        return root;
    }
    slash = strrchr(path, '/');
    if (!slash) {
        /* "vol:file" keeps "vol:"; a bare name is in the root */
        char *colon = strrchr(path, ':');
        if (colon) {
            colon[1] = '\0';
            return path;
        }
        return root;
    }
    *slash = '\0';
    return path;
}

int execlp(const char *file, const char *arg, ...)
{
    (void)file;
    (void)arg;
    errno = ENOSYS;
    return -1;
}

int usleep(useconds_t us)
{
    aar_sleep_us((uint32_t)us);
    return 0;
}

int gethostname(char *name, size_t len)
{
    static const char host[] = "amiga";
    if (!name || len < sizeof(host)) {
        errno = ENAMETOOLONG;
        return -1;
    }
    memcpy(name, host, sizeof(host));
    return 0;
}

int futimens(int fd, const struct timespec times[2])
{
    (void)fd;
    (void)times;
    errno = ENOSYS;
    return -1;
}

int flock(int fd, int operation)
{
    (void)fd;
    (void)operation;
    return 0;
}

int fchmod(int fd, mode_t mode)
{
    (void)fd;
    (void)mode;
    errno = ENOSYS;
    return -1;
}
