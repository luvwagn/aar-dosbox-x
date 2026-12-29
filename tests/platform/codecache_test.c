/*
 * Module test: the recompiler's code cache on AAR code regions.
 *
 * Writes a tiny function in the host's own machine code through the write
 * view, syncs, calls it through the execute view, then patches it and
 * checks that the new code runs. Covers x86-64 (host runner on a PC),
 * A32 (ZZ9000, or QEMU) and A64.
 */
#include "aar_codecache.h"
#include "../check.h"

#include <aar/app.h>
#include <stdlib.h>
#include <string.h>

typedef int (*ret_fn)(void);

/* Machine code for "return value;" with 0 <= value < 256. Returns its size. */
static size_t emit_return(uint8_t *p, int value)
{
#if defined(__x86_64__) || defined(__i386__)
    p[0] = 0xB8; /* mov eax, imm32 */
    p[1] = (uint8_t)value;
    p[2] = p[3] = p[4] = 0;
    p[5] = 0xC3; /* ret */
    return 6;
#elif defined(__aarch64__)
    const uint32_t mov = 0xD2800000u | ((uint32_t)value << 5); /* movz x0, #value */
    const uint32_t ret = 0xD65F03C0u;                          /* ret */
    memcpy(p, &mov, 4);
    memcpy(p + 4, &ret, 4);
    return 8;
#elif defined(__arm__) && !defined(__thumb__)
    const uint32_t mov = 0xE3A00000u | (uint32_t)value; /* mov r0, #value */
    const uint32_t bx = 0xE12FFF1Eu;                    /* bx lr */
    memcpy(p, &mov, 4);
    memcpy(p + 4, &bx, 4);
    return 8;
#else
#error "no test code for this architecture"
#endif
}

int aar_main(int argc, char **argv)
{
    uint8_t *rw = NULL, *rx = NULL;
    aarpc_code_stats st;
    size_t n;
    int rc;
    ret_fn fn;

    (void)argc;
    (void)argv;

    rc = aarpc_code_alloc(4u << 20, &rw, &rx);
    CHECK(rc == 0, "aarpc_code_alloc: %d", rc);
    if (rc != 0) {
        return CHECK_DONE("codecache_test");
    }
    if (getenv("AARPC_CODE_RWX")) {
        CHECK(rw == rx, "RWX requested, got separate views");
    } else {
        CHECK(rw != rx, "expected separate write and execute views");
    }
    CHECK(aarpc_code_rw_to_rx(rw + 100) == rx + 100, "rw to rx translation");
    CHECK(aarpc_code_alloc(4096, &rw, &rx) == AAR_E_BUSY, "second cache allowed");

    /* Write, sync, run */
    n = emit_return(rw, 42);
    aarpc_code_sync(rx, n);
    fn = (ret_fn)(void *)rx;
    CHECK(fn() == 42, "generated code returned %d", fn());

    /* Patch the same bytes, sync, run again: the new code must run */
    n = emit_return(rw, 7);
    aarpc_code_sync(rx, n);
    CHECK(fn() == 7, "patched code returned %d", fn());

    /* Code far into the cache, the way later translated blocks land */
    n = emit_return(rw + (3u << 20), 99);
    aarpc_code_sync(rx + (3u << 20), n);
    fn = (ret_fn)(void *)(rx + (3u << 20));
    CHECK(fn() == 99, "code at 3 MiB returned %d", fn());

    /* A sync through the write view is a caller bug: it is counted, not
     * sent. (With one RWX view the two addresses are the same.) */
    aarpc_code_sync(rw, 8);
    aarpc_code_get_stats(&st);
    {
        const unsigned long long want_rejected = (rw == rx) ? 0 : 1;
        CHECK(st.syncs == 4 - want_rejected, "%llu syncs", (unsigned long long)st.syncs);
        CHECK(st.rejected == want_rejected, "%llu rejected", (unsigned long long)st.rejected);
    }

    aarpc_code_free();
    CHECK(aarpc_code_alloc(4096, &rw, &rx) == 0, "realloc after free");
    aarpc_code_free();
    return CHECK_DONE("codecache_test");
}
