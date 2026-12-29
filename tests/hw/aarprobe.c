/*
 * AARPROBE: measures, on real AAR hardware, the costs that decide how fast
 * DOSBox-X can run there. Not a test: it prints numbers for a person to read.
 *
 *   aar-run aarprobe            (or aar-run aarprobe NODISPLAY / NOCODE)
 *
 * Each measurement runs for about half a second of aar_time_us() time:
 *   - the platform's own figures (aar_get_info: time resolution and call
 *     cost, cores, code limit, ...);
 *   - plain ARM speed: an integer loop in registers (no memory);
 *   - memory: write and copy bandwidth, and dependent-load latency, in a
 *     heap block, in .bss and on the stack, so an uncached or slow mapping
 *     shows up;
 *   - code regions: the same loop generated into an AAR code region and run
 *     from its rx view;
 *   - call costs: aar_time_us, aar_event_poll, aar_console_write;
 *   - display: writing a 640x480 BGRA frame into the back buffer, and
 *     aar_display_flip, with and without AAR_DISPLAY_LATEST.
 * The last line is one machine-readable line starting "AARPROBE ".
 *
 * SPDX-License-Identifier: MIT
 */
#include <aar/app.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define RUN_US 500000ull

static char summary[512];
static size_t summary_len;

static void note(const char *key, double v)
{
    summary_len += (size_t)snprintf(summary + summary_len, sizeof summary - summary_len,
                                    " %s=%.3g", key, v);
}

static uint64_t now(void) { return aar_time_us(); }

/* ---- plain CPU -------------------------------------------------------------- */

static uint32_t alu_loop(uint32_t n, uint32_t x)
{
    /* 4 ALU operations per iteration, all in registers */
    while (n--) {
        x = x * 1664525u + 1013904223u;
        x ^= x >> 13;
    }
    return x;
}

static void probe_cpu(void)
{
    uint64_t t0 = now(), t, iters = 0;
    volatile uint32_t sink = 1;
    do {
        sink = alu_loop(1000000u, sink);
        iters += 1000000u;
        t = now();
    } while (t - t0 < RUN_US);
    {
        double mops = (double)iters * 4.0 / (double)(t - t0);
        printf("cpu    integer loop               %8.1f M ops/s\n", mops);
        note("cpu_mops", mops);
    }
}

/* ---- memory ----------------------------------------------------------------- */

static double bandwidth_write(uint8_t *p, size_t bytes)
{
    uint64_t t0 = now(), t, done = 0;
    do {
        memset(p, (int)(done & 0xff), bytes);
        done += bytes;
        t = now();
    } while (t - t0 < RUN_US);
    return (double)done / (double)(t - t0);   /* MB/s (bytes per us) */
}

static double bandwidth_copy(uint8_t *dst, const uint8_t *src, size_t bytes)
{
    uint64_t t0 = now(), t, done = 0;
    do {
        memcpy(dst, src, bytes);
        done += bytes;
        t = now();
    } while (t - t0 < RUN_US);
    return (double)done / (double)(t - t0);
}

/* Average time of one dependent load, walking a random cycle through the
 * block: about 2-5 ns from cache, about 100+ ns from uncached DRAM. */
static double latency_ns(uint32_t *p, size_t words)
{
    size_t i;
    uint32_t idx = 0, x = 12345;
    uint64_t t0, t, loads = 0;

    for (i = 0; i < words; i++)
        p[i] = (uint32_t)i;
    for (i = words - 1; i > 0; i--) {     /* Sattolo: one cycle through all */
        size_t j;
        uint32_t tmp;
        x = x * 1103515245u + 12345u;
        j = (size_t)(x % (uint32_t)i);
        tmp = p[i];
        p[i] = p[j];
        p[j] = tmp;
    }
    t0 = now();
    do {
        for (i = 0; i < 100000; i++)
            idx = p[idx];
        loads += 100000;
        t = now();
    } while (t - t0 < RUN_US);
    if (idx == 0xffffffffu)
        printf("(unreachable)\n");
    return (double)(t - t0) * 1000.0 / (double)loads;
}

static uint8_t bss_block[256 * 1024];

static void probe_memory(void)
{
    const size_t big = 8u << 20, small = 16u << 10;
    uint8_t *a = malloc(big), *b = malloc(big);
    uint8_t stack_block[32 * 1024];

    if (!a || !b) {
        printf("memory: could not allocate 2 x 8 MiB\n");
        free(a);
        free(b);
        return;
    }
    {
        double w = bandwidth_write(a, big), c = bandwidth_copy(b, a, big);
        double l_big = latency_ns((uint32_t *)a, big / 4);
        double l_small = latency_ns((uint32_t *)a, small / 4);
        printf("heap   8 MiB write / copy         %8.1f / %.1f MB/s\n", w, c);
        printf("heap   load latency 8 MiB / 16 KiB %7.1f / %.1f ns\n", l_big, l_small);
        note("heap_write_mbs", w);
        note("heap_copy_mbs", c);
        note("heap_lat_ns", l_big);
        note("l1_lat_ns", l_small);
    }
    {
        double w = bandwidth_write(bss_block, sizeof bss_block);
        double l = latency_ns((uint32_t *)bss_block, sizeof bss_block / 4);
        printf("bss    256 KiB write / latency    %8.1f MB/s / %.1f ns\n", w, l);
        note("bss_write_mbs", w);
    }
    {
        double w = bandwidth_write(stack_block, sizeof stack_block);
        printf("stack  32 KiB write               %8.1f MB/s\n", w);
        note("stack_write_mbs", w);
    }
    free(a);
    free(b);
}

/* ---- code regions ------------------------------------------------------------ */

static void probe_code(void)
{
    aar_code_region r;
    int rc = aar_code_alloc(1u << 20, AAR_CODE_DUAL, &r);
    uint32_t *w;
    uint32_t (*fn)(uint32_t);
    uint64_t t0, t, iters = 0;

    if (rc != AAR_OK) {
        printf("code   aar_code_alloc failed (%d)\n", rc);
        return;
    }
#if defined(__arm__)
    /* loop: subs r0, r0, #1 ; bne loop ; bx lr  (ARM state) */
    w = (uint32_t *)r.rw;
    w[0] = 0xe2500001u;   /* subs r0, r0, #1 */
    w[1] = 0x1afffffdu;   /* bne  w[0] */
    w[2] = 0xe12fff1eu;   /* bx   lr */
    rc = aar_code_sync(r.rx, 12);
    if (rc != AAR_OK) {
        printf("code   aar_code_sync failed (%d)\n", rc);
        aar_code_free(&r);
        return;
    }
    fn = (uint32_t (*)(uint32_t))(uintptr_t)r.rx;
    t0 = now();
    do {
        fn(1000000u);
        iters += 1000000u;
        t = now();
    } while (t - t0 < RUN_US);
    {
        double mloops = (double)iters / (double)(t - t0);
        printf("code   generated loop (code region) %6.1f M iterations/s\n", mloops);
        note("code_mloops", mloops);
    }
    {
        /* the same loop compiled, for comparison */
        volatile uint32_t n;
        iters = 0;
        t0 = now();
        do {
            for (n = 1000000u; n; n--) {
            }
            iters += 1000000u;
            t = now();
        } while (t - t0 < RUN_US);
        printf("code   same loop, image's own code  %6.1f M iterations/s (volatile counter)\n",
               (double)iters / (double)(t - t0));
    }
    {
        /* cost of syncing one small block, as the recompiler does per block */
        uint64_t n = 0;
        t0 = now();
        do {
            aar_code_sync(r.rx, 64);
            n++;
            t = now();
        } while (t - t0 < RUN_US / 2);
        printf("code   aar_code_sync(64 bytes)      %8.2f us each\n", (double)(t - t0) / (double)n);
        note("code_sync_us", (double)(t - t0) / (double)n);
    }
#else
    (void)w;
    (void)fn;
    (void)t0;
    (void)t;
    (void)iters;
    printf("code   (ARM only)\n");
#endif
    aar_code_free(&r);
}

/* ---- calls ------------------------------------------------------------------- */

static void probe_calls(void)
{
    uint64_t t0, t, n;
    aar_event ev[16];
    uint32_t got;

    n = 0;
    t0 = now();
    do {
        now();
        n++;
        t = now();
    } while (t - t0 < RUN_US);
    printf("call   aar_time_us                  %8.3f us each\n", (double)(t - t0) / (double)(2 * n));
    note("time_us", (double)(t - t0) / (double)(2 * n));

    n = 0;
    t0 = now();
    do {
        aar_event_poll(ev, 16, &got);
        n++;
        t = now();
    } while (t - t0 < RUN_US);
    printf("call   aar_event_poll               %8.3f us each\n", (double)(t - t0) / (double)n);
    note("event_poll_us", (double)(t - t0) / (double)n);

    {
        static const char line[] = "aarprobe: console line\n";
        uint32_t wrote;
        int i;
        t0 = now();
        for (i = 0; i < 20; i++)
            aar_console_write(line, sizeof line - 1, &wrote);
        t = now();
        printf("call   aar_console_write (1 line)   %8.1f us each\n", (double)(t - t0) / 20.0);
        note("console_us", (double)(t - t0) / 20.0);
    }
}

/* ---- display ------------------------------------------------------------------ */

static void probe_display_mode(uint32_t flags, const char *name, const char *key)
{
    aar_surface s;
    int rc = aar_display_open(640, 480, AAR_FMT_BGRA8888, flags, &s);
    uint64_t t0, t, n = 0, tw = 0, tf = 0;
    uint8_t fill = 0;
    uint32_t y;

    if (rc != AAR_OK) {
        printf("disp   %s: aar_display_open failed (%d)\n", name, rc);
        return;
    }
    t0 = now();
    do {
        uint64_t a = now(), b;
        for (y = 0; y < s.height; y++)
            memset((uint8_t *)s.back + (size_t)y * s.pitch, fill, s.width * 4u);
        b = now();
        tw += b - a;
        aar_display_flip(s.id);
        tf += now() - b;
        fill += 8;
        n++;
        t = now();
    } while (t - t0 < 2 * RUN_US);
    printf("disp   %-8s %u frames: write %.2f ms, flip %.2f ms each (%.1f fps)\n",
           name, (unsigned)n, (double)tw / 1000.0 / (double)n, (double)tf / 1000.0 / (double)n,
           (double)n * 1e6 / (double)(t - t0));
    note(key, (double)tf / 1000.0 / (double)n);
    if (flags == 0)
        note("frame_write_ms", (double)tw / 1000.0 / (double)n);
    aar_display_close(s.id);
}

int aar_main(int argc, char **argv)
{
    aar_info info;
    int i, display = 1, code = 1;

    for (i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "NODISPLAY") || !strcmp(argv[i], "nodisplay"))
            display = 0;
        if (!strcmp(argv[i], "NOCODE") || !strcmp(argv[i], "nocode"))
            code = 0;
    }
    printf("AARPROBE 1.0 - what DOSBox-X's speed depends on\n");
    memset(&info, 0, sizeof info);
    info.size = sizeof info;
    if (aar_get_info(&info) == AAR_OK) {
        printf("info   platform %u, groups %#x, cores %u, code limit %u KiB\n",
               (unsigned)info.platform_id, (unsigned)info.groups, (unsigned)info.app_cores,
               (unsigned)(info.code_limit >> 10));
        printf("info   time resolution %u ns, time call %u ns, sleep granule %u us\n",
               (unsigned)info.time_resolution_ns, (unsigned)info.time_call_ns,
               (unsigned)info.sleep_granule_us);
    }
    probe_cpu();
    probe_memory();
    if (code && (info.groups & AAR_GROUP_CODEGEN))
        probe_code();
    probe_calls();
    if (display && (info.groups & AAR_GROUP_DISPLAY)) {
        probe_display_mode(0, "sync", "flip_ms");
        probe_display_mode(AAR_DISPLAY_LATEST, "latest", "flip_latest_ms");
    }
    printf("AARPROBE%s\n", summary);
    return 0;
}
