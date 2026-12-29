/*
 * Code cache for DOSBox-X's recompiler, on AAR code regions (API 0.7).
 *
 * DOSBox-X already supports a code cache that is written through one
 * mapping and executed through another (dyncore method "dual rw/rx").
 * AAR's AAR_CODE_DUAL regions are exactly that, so the patch in
 * patches/dosbox-x only has to call these functions.
 *
 * Plain C, no DOSBox-X headers, so it can be tested on its own.
 */
#ifndef DOSBOX_X_AAR_CODECACHE_H
#define DOSBOX_X_AAR_CODECACHE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct aarpc_code_stats {
    uint64_t syncs;        /* aarpc_code_sync calls that reached aar_code_sync */
    uint64_t synced_bytes; /* bytes covered by those calls */
    uint64_t rejected;     /* sync ranges outside the region (a bug in the caller) */
} aarpc_code_stats;

/* Allocate the code cache: at least `bytes`, rounded up by AAR. On success
 * *rw is where code is written and *rx where the same bytes execute
 * (*rw == *rx only for a single RWX view, which the environment variable
 * AARPC_CODE_RWX=1 requests for tests under QEMU). Returns 0, or a
 * negative AAR_E_* code when the platform has no code generation group or
 * no memory. Only one cache exists at a time. */
int aarpc_code_alloc(size_t bytes, uint8_t **rw, uint8_t **rx);

/* Make `bytes` of freshly written code at `rx` (an address in the execute
 * view) visible to instruction fetch. Must be called before the code runs. */
void aarpc_code_sync(const void *rx, size_t bytes);

/* Translate an address in the write view to the execute view. */
void *aarpc_code_rw_to_rx(const void *rw);

/* Free the cache. */
void aarpc_code_free(void);

/* Bytes of private memory the app may still take (its limit, or what the pool
 * has if that is less); 0 when the platform does not say. */
uint64_t aarpc_memory_left(void);

/* Bytes of code regions the app may still allocate (8 MiB on the PC runner,
 * 64 MiB on the ZZ9000 with runtime 0.9). */
uint64_t aarpc_code_left(void);

/* What the recompiler counts about its cache (core_dynrec). */
typedef struct aarpc_drc_counts {
    uint64_t blocks;         /* blocks translated */
    uint64_t fills;          /* times the cache was full and started again */
    uint64_t pages_recycled; /* code pages dropped to make room for another */
    uint64_t bytes;          /* the size of the cache */
    uint64_t want_bytes;     /* set before the start: the size to ask for (-aarcache=<MB>), 0 for the usual one */
} aarpc_drc_counts;
extern aarpc_drc_counts aarpc_drc;

/* Counters, for tests and for diagnosing a missed sync on the target. */
void aarpc_code_get_stats(aarpc_code_stats *out);

#ifdef __cplusplus
}
#endif

#endif
