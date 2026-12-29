/*
 * Runs a real AAR A32 image (the file that goes to the Amiga) on the host
 * runner's aar_* implementation, under qemu-arm.
 *
 * This is an app for the host runner, built for 32-bit ARM Linux (armhf) and
 * run under QEMU user mode. Its aar_main loads the image named by its first
 * argument with the AAR SDK's reference loader (loader/aar_load.c: every rule
 * of spec 2.2 and 2.3, segments, zeroed memory, RELATIVE relocations), then
 * enters it with the runner's function table, as aar.library would on the
 * card. The image then draws, reads input, plays audio, maps code regions and
 * opens files through the runner: display, input, audio, files, code
 * generation and block stores all behave as for any host-runner app.
 *
 *   image_loader [runner options] -- <image> [image arguments]
 *
 * The image's argv[0] is its file name. Its private heap is this loader's
 * own, AAR_IMAGE_HEAP_MIB (default 192) MiB, as MAXMEM= gives it under
 * aar-run: the runner's arena is 8 MiB, enough for its own tests but not for
 * an app whose malloc reaches the table (a host-runner app uses the host's
 * malloc instead). Code regions stay the runner's. What this does not
 * reproduce: the
 * ZZ9000's timing, caches and memory limits, aar.library and the transport
 * to the Amiga, aar-run, and the entry state of spec 3.2 (the image is
 * entered with a C call on the runner's stack, which is larger than AAR's
 * 1 MiB).
 *
 * Based on load_image() of libaar/tests/loader.c (MIT, AAR SDK).
 */
#include <aar/app.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>

#include "aar_load.h"

#if !defined(__arm__)
#error "image_loader runs A32 images: build it for 32-bit ARM Linux"
#endif

#define PAGE_BYTES 4096u

extern const aar_api *aar_api_ptr;  /* bound by the host runner before aar_main */

/* ---- The image's private heap -------------------------------------------- */

static uint8_t *heap_base;
static uint64_t heap_limit, heap_committed;

static void heap_range(void **base, uint64_t *bytes)
{
    if (base)
        *base = heap_base;
    if (bytes)
        *bytes = heap_limit;
}

static int heap_grow(uint64_t bytes, void **old_break)
{
    if (bytes % AAR_HEAP_GRANULE)
        return AAR_E_INVAL;
    if (bytes > heap_limit - heap_committed)
        return AAR_E_NOMEM;
    if (old_break)
        *old_break = heap_base + heap_committed;
    memset(heap_base + heap_committed, 0, (size_t)bytes);  /* new memory is zeroed */
    heap_committed += bytes;
    return AAR_OK;
}

static int heap_shrink(uint64_t bytes, void **new_break)
{
    if (bytes % AAR_HEAP_GRANULE || bytes > heap_committed)
        return AAR_E_INVAL;
    heap_committed -= bytes;
    if (new_break)
        *new_break = heap_base + heap_committed;
    return AAR_OK;
}

static int heap_info(aar_heap_info *out)
{
    if (!out)
        return AAR_E_INVAL;
    out->committed = heap_committed;
    out->limit = heap_limit;
    out->pool_free = heap_limit - heap_committed;
    return AAR_OK;
}

struct file_source {
    const uint8_t *data;
    uint64_t size;
};

static int file_read(void *user, uint64_t offset, void *dst, uint32_t count)
{
    const struct file_source *f = (const struct file_source *)user;

    if (offset > f->size || count > f->size - offset)
        return AAR_E_IO;
    memcpy(dst, f->data + offset, count);
    return AAR_OK;
}

static uint8_t *read_file(const char *path, size_t *size)
{
    FILE *f = fopen(path, "rb");
    uint8_t *data = NULL;
    long n;

    if (!f) {
        perror(path);
        return NULL;
    }
    if (fseek(f, 0, SEEK_END) == 0 && (n = ftell(f)) > 0 && fseek(f, 0, SEEK_SET) == 0) {
        data = (uint8_t *)malloc((size_t)n);
        if (data && fread(data, 1, (size_t)n, f) != (size_t)n) {
            free(data);
            data = NULL;
        }
        *size = (size_t)n;
    }
    fclose(f);
    if (!data)
        fprintf(stderr, "%s: cannot read\n", path);
    return data;
}

/* ---- sampling profiler ------------------------------------------------------
 * AAR_IMAGE_PROFILE=<file>: SIGPROF every millisecond of CPU time; the
 * interrupted pc is counted per 16 bytes of the image, or per 64 KiB outside
 * it (the recompiler's code region, the runner, libc). tools/profile_report.py
 * turns the file and the image's .elf into a list by function. */
#include <signal.h>
#include <sys/time.h>
#include <ucontext.h>
#include <unistd.h>

static uint32_t *prof_hist;
static uintptr_t prof_base, prof_size;
static struct { uintptr_t page; uint32_t n; } prof_out[64];
static uint32_t prof_out_other, prof_total;
static const char *prof_path;
#define PROF_PC_BITS 16
static struct { uintptr_t pc; uint32_t n; } prof_pc[1u << PROF_PC_BITS];

static void prof_tick(int sig, siginfo_t *si, void *ctx)
{
    const ucontext_t *uc = (const ucontext_t *)ctx;
    const uintptr_t pc = (uintptr_t)uc->uc_mcontext.arm_pc;
    unsigned i;

    (void)sig;
    (void)si;
    prof_total++;
    if (pc - prof_base < prof_size) {
        prof_hist[(pc - prof_base) >> 4]++;
        return;
    }
    {   /* exact addresses outside the image (generated code), hashed */
        uint32_t h = (uint32_t)((pc >> 2) * 2654435761u) >> (32 - PROF_PC_BITS);
        for (i = 0; i < 8; i++, h = (h + 1) & ((1u << PROF_PC_BITS) - 1)) {
            if (prof_pc[h].pc == pc || prof_pc[h].n == 0) {
                prof_pc[h].pc = pc;
                prof_pc[h].n++;
                break;
            }
        }
    }
    for (i = 0; i < 64; i++) {
        if (prof_out[i].page == (pc >> 16) || prof_out[i].n == 0) {
            prof_out[i].page = pc >> 16;
            prof_out[i].n++;
            return;
        }
    }
    prof_out_other++;
}

static void prof_dump(void)
{
    FILE *f;
    uintptr_t i;
    struct itimerval off = { { 0, 0 }, { 0, 0 } };

    setitimer(ITIMER_PROF, &off, NULL);
    if (!prof_path || !(f = fopen(prof_path, "w")))
        return;
    fprintf(f, "total %u\n", (unsigned)prof_total);
    for (i = 0; i < 64 && prof_out[i].n; i++)
        fprintf(f, "outside %#lx %u\n", (unsigned long)(prof_out[i].page << 16), (unsigned)prof_out[i].n);
    fprintf(f, "outside other %u\n", (unsigned)prof_out_other);
    for (i = 0; i < prof_size >> 4; i++)
        if (prof_hist[i])
            fprintf(f, "image %#lx %u\n", (unsigned long)(i << 4), (unsigned)prof_hist[i]);
    /* The busiest addresses outside the image, each with the code around it
     * ("code <address> <words>", written through write() so that memory which
     * is gone by now gives an error instead of a fault): tools/profile_report.py
     * --code disassembles them. */
    for (i = 0; i < 40; i++) {
        uintptr_t j, best = 0, start;
        uint32_t words[96];
        int fd[2];
        for (j = 1; j < (1u << PROF_PC_BITS); j++)
            if (prof_pc[j].n > prof_pc[best].n)
                best = j;
        if (prof_pc[best].n < 8)
            break;
        fprintf(f, "pc %#lx %u\n", (unsigned long)prof_pc[best].pc, (unsigned)prof_pc[best].n);
        start = (prof_pc[best].pc & ~(uintptr_t)3) - 64 * 4;
        if (pipe(fd) == 0) {
            if (write(fd[1], (const void *)start, sizeof words) == (ssize_t)sizeof words &&
                read(fd[0], words, sizeof words) == (ssize_t)sizeof words) {
                fprintf(f, "code %#lx", (unsigned long)start);
                for (j = 0; j < 96; j++)
                    fprintf(f, " %08x", (unsigned)words[j]);
                fprintf(f, "\n");
            }
            close(fd[0]);
            close(fd[1]);
        }
        prof_pc[best].n = 0;
    }
    fclose(f);
    prof_path = NULL;
}

static void prof_start(uintptr_t base, uintptr_t size)
{
    struct sigaction sa;
    struct itimerval tv = { { 0, 1000 }, { 0, 1000 } };

    /* AAR_IMAGE_MAP=<file>: where the image was loaded ("<base> <size>"),
     * for tools that see absolute addresses (tools/insn_report.py). */
    if (getenv("AAR_IMAGE_MAP")) {
        FILE *f = fopen(getenv("AAR_IMAGE_MAP"), "w");
        if (f) {
            fprintf(f, "%#lx %#lx\n", (unsigned long)base, (unsigned long)size);
            fclose(f);
        }
    }
    prof_path = getenv("AAR_IMAGE_PROFILE");
    if (!prof_path)
        return;
    prof_hist = calloc(size >> 4, sizeof *prof_hist);
    if (!prof_hist)
        return;
    prof_base = base;
    prof_size = size;
    memset(&sa, 0, sizeof sa);
    sa.sa_sigaction = prof_tick;
    sa.sa_flags = SA_SIGINFO | SA_RESTART;
    sigaction(SIGPROF, &sa, NULL);
    atexit(prof_dump);
    setitimer(ITIMER_PROF, &tv, NULL);
}

int aar_main(int argc, char **argv)
{
    struct file_source src;
    struct aar_load_plan plan;
    const char *why = NULL;
    uint64_t align, top, entry = 0;
    uint8_t *img, *raw, *base;
    size_t size = 0;
    const char *name;
    int (*enter)(const aar_api *, int, char **);
    static aar_api table;
    int rc;

    if (argc < 2) {
        fprintf(stderr, "usage: image_loader [runner options] -- <image> [arguments]\n");
        return 2;
    }
    img = read_file(argv[1], &size);
    if (!img)
        return 2;
    src.data = img;
    src.size = size;
    rc = aar_load_plan(file_read, &src, size, AAR_PROFILE_A32, &plan, &why);
    if (rc != AAR_OK) {
        fprintf(stderr, "%s: refused (code %d): %s\n", argv[1], rc, why ? why : "?");
        return 2;
    }
    /* What a platform checks before it admits the image (spec 2.3). */
    if ((plan.groups_required & ~aar_api_ptr->groups) != 0) {
        fprintf(stderr, "%s: needs groups %#x the runner lacks (AAR_E_NOGROUP)\n", argv[1],
                (unsigned)(plan.groups_required & ~aar_api_ptr->groups));
        return 2;
    }
    fprintf(stderr, "image_loader: note: stack %u KiB, heap at least %u MiB, groups %#x + %#x\n",
            (unsigned)((plan.stack_bytes ? plan.stack_bytes : (1u << 20)) >> 10),
            (unsigned)plan.min_heap_mib, (unsigned)plan.groups_required,
            (unsigned)plan.groups_optional);
    align = plan.align > PAGE_BYTES ? plan.align : PAGE_BYTES;
    top = (plan.span + PAGE_BYTES - 1u) & ~(uint64_t)(PAGE_BYTES - 1u);
    raw = mmap(NULL, (size_t)(top + align), PROT_READ | PROT_WRITE | PROT_EXEC,
               MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (raw == MAP_FAILED) {
        perror("mmap");
        return 2;
    }
    base = (uint8_t *)(((uintptr_t)raw + (uintptr_t)align - 1u) & ~((uintptr_t)align - 1u));
    rc = aar_load_place(&plan, file_read, &src, base, (uint64_t)(uintptr_t)base, top, &entry, &why);
    if (rc != AAR_OK) {
        fprintf(stderr, "%s: could not be placed (code %d): %s\n", argv[1], rc, why ? why : "?");
        return 2;
    }
    __builtin___clear_cache((char *)base, (char *)base + top);
    free(img);
    fprintf(stderr, "image_loader: %s placed, %llu bytes, entry offset %#llx\n", argv[1],
            (unsigned long long)top, (unsigned long long)(entry - (uint64_t)(uintptr_t)base));

    {
        const char *mib = getenv("AAR_IMAGE_HEAP_MIB");
        heap_limit = (uint64_t)(mib ? strtoul(mib, NULL, 10) : 192u) * AAR_HEAP_GRANULE;
        if (heap_limit < (uint64_t)plan.min_heap_mib * AAR_HEAP_GRANULE) {
            fprintf(stderr, "%s: the note asks for at least %u MiB of heap\n", argv[1],
                    (unsigned)plan.min_heap_mib);
            return 2;
        }
        heap_base = mmap(NULL, (size_t)heap_limit, PROT_READ | PROT_WRITE,
                         MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        if (heap_base == MAP_FAILED) {
            perror("mmap heap");
            return 2;
        }
        table = *aar_api_ptr;
        table.heap_range = heap_range;
        table.heap_grow = heap_grow;
        table.heap_shrink = heap_shrink;
        table.heap_info = heap_info;
    }

    name = strrchr(argv[1], '/');
    argv[1] = (char *)(name ? name + 1 : argv[1]);
    enter = (int (*)(const aar_api *, int, char **))(uintptr_t)entry;
    prof_start((uintptr_t)base, (uintptr_t)top);
    rc = enter(&table, argc - 1, argv + 1);
    prof_dump();
    return rc;
}
