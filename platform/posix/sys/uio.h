/* <sys/uio.h> for AAR (Amiga builds only): the type libslirp describes its
 * buffers with. No readv or writev. */
#ifndef AARPC_SYS_UIO_H
#define AARPC_SYS_UIO_H
#include <stddef.h>
struct iovec {
    void *iov_base;
    size_t iov_len;
};
#endif
