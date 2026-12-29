/*
 * PhysicsFS platform layer for AAR images (PHYSFS_PLATFORM_AAR, set by
 * patches/dosbox-x/0006). DOSBox-X uses PhysicsFS to mount zip and other
 * archives as DOS drives.
 *
 * File access is the AAR C library's POSIX calls; directories come from
 * platform/posix/dirent.c. AAR apps have one thread, so the mutexes are
 * counters. Relative paths resolve under the directory the AAR client chose,
 * which serves as base, user and preference directory alike ("/"). No
 * CD-ROMs.
 *
 * Based on physfs_platform_posix.c and physfs_platform_unix.c (zlib licence,
 * Ryan C. Gordon).
 */
#define __PHYSICSFS_INTERNAL__
#include "physfs_platforms.h"

#ifdef PHYSFS_PLATFORM_AAR

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#include "physfs_internal.h"

static PHYSFS_ErrorCode errcodeFromErrnoError(const int err)
{
    switch (err) {
    case 0: return PHYSFS_ERR_OK;
    case EACCES: return PHYSFS_ERR_PERMISSION;
    case EPERM: return PHYSFS_ERR_PERMISSION;
    case EIO: return PHYSFS_ERR_IO;
    case ENAMETOOLONG: return PHYSFS_ERR_BAD_FILENAME;
    case ENOENT: return PHYSFS_ERR_NOT_FOUND;
    case ENOSPC: return PHYSFS_ERR_NO_SPACE;
    case ENOTDIR: return PHYSFS_ERR_NOT_FOUND;
    case EISDIR: return PHYSFS_ERR_NOT_A_FILE;
    case EROFS: return PHYSFS_ERR_READ_ONLY;
    case EBUSY: return PHYSFS_ERR_BUSY;
    case ENOMEM: return PHYSFS_ERR_OUT_OF_MEMORY;
    case ENOTEMPTY: return PHYSFS_ERR_DIR_NOT_EMPTY;
    default: return PHYSFS_ERR_OS_ERROR;
    }
}

static PHYSFS_ErrorCode errcodeFromErrno(void)
{
    return errcodeFromErrnoError(errno);
}

/* PhysicsFS wants a directory to end in its separator. "/" is the AAR root
 * once platform/posix/amigapath.c drops the leading "/" of what is built
 * from it. */
static char *rootDir(void)
{
    char *retval = (char *)allocator.Malloc(2);
    BAIL_IF(!retval, PHYSFS_ERR_OUT_OF_MEMORY, NULL);
    retval[0] = '/';
    retval[1] = '\0';
    return retval;
}

int __PHYSFS_platformInit(void) { return 1; }
void __PHYSFS_platformDeinit(void) { }

void __PHYSFS_platformDetectAvailableCDs(PHYSFS_StringCallback cb, void *data)
{
    (void)cb;
    (void)data;
}

char *__PHYSFS_platformCalcBaseDir(const char *argv0)
{
    (void)argv0;
    return rootDir();
}

char *__PHYSFS_platformCalcUserDir(void)
{
    return rootDir();
}

char *__PHYSFS_platformCalcPrefDir(const char *org, const char *app)
{
    (void)org;
    (void)app;
    return rootDir();
}

PHYSFS_EnumerateCallbackResult __PHYSFS_platformEnumerate(const char *dirname,
                               PHYSFS_EnumerateCallback callback,
                               const char *origdir, void *callbackdata)
{
    DIR *dir;
    struct dirent *ent;
    PHYSFS_EnumerateCallbackResult retval = PHYSFS_ENUM_OK;

    dir = opendir(dirname);
    BAIL_IF(dir == NULL, errcodeFromErrno(), PHYSFS_ENUM_ERROR);
    while ((retval == PHYSFS_ENUM_OK) && ((ent = readdir(dir)) != NULL)) {
        retval = callback(callbackdata, origdir, ent->d_name);
        if (retval == PHYSFS_ENUM_ERROR)
            PHYSFS_setErrorCode(PHYSFS_ERR_APP_CALLBACK);
    }
    closedir(dir);
    return retval;
}

int __PHYSFS_platformMkDir(const char *path)
{
    BAIL_IF(mkdir(path, S_IRWXU) == -1, errcodeFromErrno(), 0);
    return 1;
}

static void *doOpen(const char *filename, int mode)
{
    const int appending = (mode & O_APPEND);
    int fd;
    int *retval;

    errno = 0;
    mode &= ~O_APPEND;
    fd = open(filename, mode, S_IRUSR | S_IWUSR);
    BAIL_IF(fd < 0, errcodeFromErrno(), NULL);
    if (appending && lseek(fd, 0, SEEK_END) < 0) {
        const int err = errno;
        close(fd);
        BAIL(errcodeFromErrnoError(err), NULL);
    }
    retval = (int *)allocator.Malloc(sizeof(int));
    if (!retval) {
        close(fd);
        BAIL(PHYSFS_ERR_OUT_OF_MEMORY, NULL);
    }
    *retval = fd;
    return retval;
}

void *__PHYSFS_platformOpenRead(const char *filename)
{
    return doOpen(filename, O_RDONLY);
}

void *__PHYSFS_platformOpenWrite(const char *filename)
{
    return doOpen(filename, O_WRONLY | O_CREAT | O_TRUNC);
}

void *__PHYSFS_platformOpenAppend(const char *filename)
{
    return doOpen(filename, O_WRONLY | O_CREAT | O_APPEND);
}

PHYSFS_sint64 __PHYSFS_platformRead(void *opaque, void *buffer, PHYSFS_uint64 len)
{
    ssize_t rc;
    if (!__PHYSFS_ui64FitsAddressSpace(len))
        BAIL(PHYSFS_ERR_INVALID_ARGUMENT, -1);
    rc = read(*(int *)opaque, buffer, (size_t)len);
    BAIL_IF(rc == -1, errcodeFromErrno(), -1);
    return (PHYSFS_sint64)rc;
}

PHYSFS_sint64 __PHYSFS_platformWrite(void *opaque, const void *buffer, PHYSFS_uint64 len)
{
    ssize_t rc;
    if (!__PHYSFS_ui64FitsAddressSpace(len))
        BAIL(PHYSFS_ERR_INVALID_ARGUMENT, -1);
    rc = write(*(int *)opaque, buffer, (size_t)len);
    BAIL_IF(rc == -1, errcodeFromErrno(), -1);
    return (PHYSFS_sint64)rc;
}

int __PHYSFS_platformSeek(void *opaque, PHYSFS_uint64 pos)
{
    BAIL_IF(lseek(*(int *)opaque, (off_t)pos, SEEK_SET) == -1, errcodeFromErrno(), 0);
    return 1;
}

PHYSFS_sint64 __PHYSFS_platformTell(void *opaque)
{
    const PHYSFS_sint64 retval = (PHYSFS_sint64)lseek(*(int *)opaque, 0, SEEK_CUR);
    BAIL_IF(retval == -1, errcodeFromErrno(), -1);
    return retval;
}

PHYSFS_sint64 __PHYSFS_platformFileLength(void *opaque)
{
    struct stat statbuf;
    BAIL_IF(fstat(*(int *)opaque, &statbuf) == -1, errcodeFromErrno(), -1);
    return (PHYSFS_sint64)statbuf.st_size;
}

int __PHYSFS_platformFlush(void *opaque)
{
    (void)opaque;  /* AAR file writes are not buffered by the C library */
    return 1;
}

void __PHYSFS_platformClose(void *opaque)
{
    (void)close(*(int *)opaque);
    allocator.Free(opaque);
}

int __PHYSFS_platformDelete(const char *path)
{
    BAIL_IF(remove(path) == -1, errcodeFromErrno(), 0);
    return 1;
}

int __PHYSFS_platformStat(const char *fname, PHYSFS_Stat *st, const int follow)
{
    struct stat statbuf;
    (void)follow;  /* AmigaDOS links are followed by the filesystem */
    BAIL_IF(stat(fname, &statbuf) == -1, errcodeFromErrno(), 0);
    if (S_ISDIR(statbuf.st_mode)) {
        st->filetype = PHYSFS_FILETYPE_DIRECTORY;
        st->filesize = 0;
    } else {
        st->filetype = PHYSFS_FILETYPE_REGULAR;
        st->filesize = statbuf.st_size;
    }
    st->modtime = statbuf.st_mtime;
    st->createtime = statbuf.st_mtime;
    st->accesstime = statbuf.st_mtime;
    st->readonly = (statbuf.st_mode & S_IWUSR) == 0;
    return 1;
}

/* One thread: a mutex only counts nested grabs. */
void *__PHYSFS_platformGetThreadID(void) { return (void *)1; }

void *__PHYSFS_platformCreateMutex(void)
{
    int *m = (int *)allocator.Malloc(sizeof(int));
    BAIL_IF(!m, PHYSFS_ERR_OUT_OF_MEMORY, NULL);
    *m = 0;
    return m;
}

void __PHYSFS_platformDestroyMutex(void *mutex) { allocator.Free(mutex); }
int __PHYSFS_platformGrabMutex(void *mutex) { ++*(int *)mutex; return 1; }
void __PHYSFS_platformReleaseMutex(void *mutex) { --*(int *)mutex; }

#endif /* PHYSFS_PLATFORM_AAR */
