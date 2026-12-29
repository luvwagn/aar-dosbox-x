/*
 * statvfs() for AAR on aar_get_volume_info. See sys/statvfs.h.
 */
#include "sys/statvfs.h"

#include <aar/app.h>
#include <errno.h>
#include <string.h>

#include "amigapath.h"

int statvfs(const char *path, struct statvfs *buf)
{
    aar_volume_info vi;
    unsigned long bs;
    int rc;
    char amiga[256];

    if (!path || !buf) {
        errno = EINVAL;
        return -1;
    }
    if (aarpc_amiga_path(path, amiga, sizeof amiga) != 0) {
        errno = ENAMETOOLONG;
        return -1;
    }
    memset(&vi, 0, sizeof(vi));
    vi.size = sizeof(vi);
    rc = aar_get_volume_info(amiga, &vi);
    if (rc != AAR_OK) {
        errno = (rc == AAR_E_NOENT) ? ENOENT : EIO;
        return -1;
    }
    bs = vi.block_bytes ? vi.block_bytes : 512u;
    memset(buf, 0, sizeof(*buf));
    buf->f_bsize = bs;
    buf->f_frsize = bs;
    /* Counts in blocks; capped so a volume over 2 TiB still reads as large. */
    buf->f_blocks = (fsblkcnt_t)((vi.total_bytes / bs) > 0xFFFFFFFFull ? 0xFFFFFFFFul : vi.total_bytes / bs);
    buf->f_bfree = (fsblkcnt_t)((vi.free_bytes / bs) > 0xFFFFFFFFull ? 0xFFFFFFFFul : vi.free_bytes / bs);
    buf->f_bavail = buf->f_bfree;
    buf->f_flag = (vi.flags & AAR_VOLF_READONLY) ? ST_RDONLY : 0u;
    buf->f_namemax = AAR_NAME_MAX;
    return 0;
}
