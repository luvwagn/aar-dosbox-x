/*
 * Directory functions for AAR on aar_file_list_*. See dirent.h.
 */
#define _POSIX_C_SOURCE 200809L  /* strdup */

#include "dirent.h"

#include <aar/app.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>

#include "amigapath.h"
#include "aar_prof.h"

struct aarpc_dir {
    int list;           /* aar_file_list id, or -1 after the end */
    long pos;           /* entries returned so far */
    char *path;         /* kept for rewinddir and seekdir */
    struct dirent entry;
};

static int set_errno(int rc)
{
    switch (rc) {
    case AAR_E_NOENT: errno = ENOENT; break;
    case AAR_E_ACCES: errno = EACCES; break;
    case AAR_E_NOMEM: errno = ENOMEM; break;
    case AAR_E_INVAL: errno = ENOTDIR; break;
    default: errno = EIO; break;
    }
    return -1;
}

DIR *opendir(const char *path)
{
    DIR *dir;
    int list;
    char amiga[256];

    if (!path) {
        errno = EINVAL;
        return NULL;
    }
    if (aarpc_amiga_path(path, amiga, sizeof amiga) != 0) {
        errno = ENAMETOOLONG;
        return NULL;
    }
    {
        const uint64_t t = aarprof_begin();
        list = aar_file_list_open(amiga);
        aarprof_end(AARPROF_F_DIR, t);
    }
    if (list < 0) {
        set_errno(list);
        return NULL;
    }
    dir = (DIR *)calloc(1, sizeof(*dir));
    if (dir) {
        dir->path = strdup(amiga);
    }
    if (!dir || !dir->path) {
        aar_file_list_close(list);
        free(dir);
        errno = ENOMEM;
        return NULL;
    }
    dir->list = list;
    return dir;
}

struct dirent *readdir(DIR *dir)
{
    aar_dirent e;
    int rc;

    if (!dir || dir->list < 0) {
        return NULL;
    }
    {
        const uint64_t t = aarprof_begin();
        rc = aar_file_list_next(dir->list, &e);
        aarprof_end(AARPROF_F_DIR, t);
    }
    if (rc != AAR_OK) {
        /* AAR_E_NOENT is the end of the list; it is not an error. */
        aar_file_list_close(dir->list);
        dir->list = -1;
        if (rc != AAR_E_NOENT) {
            set_errno(rc);
        }
        return NULL;
    }
    dir->entry.d_ino = (ino_t)(++dir->pos);
    dir->entry.d_type = (e.mode == AAR_MODE_DIR) ? DT_DIR : DT_REG;
    strncpy(dir->entry.d_name, e.name, sizeof(dir->entry.d_name) - 1);
    dir->entry.d_name[sizeof(dir->entry.d_name) - 1] = 0;
    return &dir->entry;
}

int closedir(DIR *dir)
{
    if (!dir) {
        errno = EBADF;
        return -1;
    }
    if (dir->list >= 0) {
        aar_file_list_close(dir->list);
    }
    free(dir->path);
    free(dir);
    return 0;
}

void rewinddir(DIR *dir)
{
    if (!dir) {
        return;
    }
    if (dir->list >= 0) {
        aar_file_list_close(dir->list);
    }
    dir->list = aar_file_list_open(dir->path);
    dir->pos = 0;
}

long telldir(DIR *dir)
{
    return dir ? dir->pos : -1;
}

void seekdir(DIR *dir, long pos)
{
    /* AAR lists are forward-only: start again and skip. */
    rewinddir(dir);
    while (dir && dir->pos < pos && readdir(dir)) {
    }
}
