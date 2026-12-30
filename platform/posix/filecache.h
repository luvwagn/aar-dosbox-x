/*
 * A cache for files on Amiga drives (filecache.c), between the C library's
 * system calls (wrapped in blockfs.c) and the AAR file calls.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef AARPC_FILECACHE_H
#define AARPC_FILECACHE_H

#include <stddef.h>
#include <sys/stat.h>
#include <sys/types.h>

#ifdef __cplusplus
extern "C" {
#endif

/* For descriptors that are files: called by the wrappers in blockfs.c. Every
 * one passes a descriptor it does not know (sockets, the console) straight on. */
void aarpc_fc_opened(int fd, const char *path, int flags);
int aarpc_fc_close(int fd);
ssize_t aarpc_fc_read(int fd, void *buf, size_t count);
ssize_t aarpc_fc_write(int fd, const void *buf, size_t count);
off_t aarpc_fc_lseek(int fd, off_t offset, int whence);
int aarpc_fc_fstat(int fd, struct stat *st);

/* Writes out what is still held back for any file: before a call that looks at
 * files by their path. */
void aarpc_fc_sync(void);
/* The same, and forgets everything read so far: before a call that changes
 * files by their path (delete, rename, truncate, open with O_TRUNC). */
void aarpc_fc_forget(void);

/* Collects small writes to fd until 4 KB are together, or until a flush, a
 * close, or a read or write elsewhere needs them in the file. For callers without a
 * buffer of their own (DOSBox-X's LocalFile). */
void aarpc_file_write_behind(int fd);
/* Writes out what is held back for fd. 0, or -1 with errno. */
int aarpc_file_flush(int fd);

/* What stat found for a path in the last second, as an open on a DOS drive asks
 * several times for the same few paths. aarpc_sc_find: 1 with *rc, *st and errno as stat
 * gave them, or 0. Every change made through this image forgets it all; what a program on the
 * Amiga changes shows a second later at most. */
int aarpc_sc_find(const char *path, struct stat *st, int *rc);
void aarpc_sc_add(const char *path, const struct stat *st, int rc);
void aarpc_sc_forget(void);

#ifdef __cplusplus
}
#endif

#endif
