/*
 * Code cache for DOSBox-X's recompiler on AAR code regions. See the header.
 */
#include "aar_codecache.h"

#include <aar/app.h>
#include <stdlib.h>
#include <string.h>

static aar_code_region region;
static aarpc_code_stats stats;
aarpc_drc_counts aarpc_drc;
uint64_t aarpc_block_us, aarpc_block_bytes; /* time and bytes in the block store (blockfs.c) */

int aarpc_code_alloc(size_t bytes, uint8_t **rw, uint8_t **rx)
{
    int rc;

    if (region.rx) {
        return AAR_E_BUSY;
    }
    /* Dual mapping is what every platform with the group must grant, and
     * what DOSBox-X's dual rw/rx method expects. AARPC_CODE_RWX=1 asks for
     * one RWX view instead: QEMU user mode does not notice code rewritten
     * through a second mapping, so ARM tests under QEMU need it. */
    {
        const char *rwx = getenv("AARPC_CODE_RWX");
        const uint32_t mode = (rwx && rwx[0] == '1') ? AAR_CODE_RWX : AAR_CODE_DUAL;
        rc = aar_code_alloc((uint64_t)bytes, mode, &region);
        if (rc == AAR_E_NOSYS && mode == AAR_CODE_RWX) {
            rc = aar_code_alloc((uint64_t)bytes, AAR_CODE_DUAL, &region);
        }
    }
    if (rc != AAR_OK) {
        memset(&region, 0, sizeof(region));
        return rc;
    }
    *rw = (uint8_t *)region.rw;
    *rx = (uint8_t *)region.rx;
    return 0;
}

void aarpc_code_sync(const void *rx, size_t bytes)
{
    const uint8_t *p = (const uint8_t *)rx;
    const uint8_t *base = (const uint8_t *)region.rx;

    if (bytes == 0) {
        return;
    }
    /* AAR refuses a range outside the region's rx view; count it, so a
     * caller that passes a write-view address shows up in the stats. */
    if (!base || p < base || p + bytes > base + region.bytes) {
        ++stats.rejected;
        return;
    }
    if (aar_code_sync(rx, (uint64_t)bytes) == AAR_OK) {
        ++stats.syncs;
        stats.synced_bytes += bytes;
    } else {
        ++stats.rejected;
    }
}

void *aarpc_code_rw_to_rx(const void *rw)
{
    return (uint8_t *)region.rx + ((const uint8_t *)rw - (const uint8_t *)region.rw);
}

void aarpc_code_free(void)
{
    if (region.rx) {
        aar_code_free(&region);
        memset(&region, 0, sizeof(region));
    }
}

uint64_t aarpc_memory_left(void)
{
    aar_heap_info h;
    uint64_t left;

    memset(&h, 0, sizeof h);
    if (aar_get_heap_info(&h) != AAR_OK || h.limit < h.committed) {
        return 0;
    }
    left = h.limit - h.committed;
    return left < h.pool_free ? left : h.pool_free;
}

uint64_t aarpc_code_left(void)
{
    aar_info info;

    memset(&info, 0, sizeof info);
    info.size = sizeof info;
    if (aar_get_info(&info) != AAR_OK || info.code_limit < info.code_used) {
        return 0;
    }
    return info.code_limit - info.code_used;
}

void aarpc_code_get_stats(aarpc_code_stats *out)
{
    *out = stats;
}
