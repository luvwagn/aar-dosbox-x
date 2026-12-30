/* blockfs.c against a store in memory: random reads, writes and seeks give the
 * same bytes as a plain array, and sequential 512 byte reads (what DOSBox-X
 * does) take few calls to the store. Runs on the PC:
 *   cc -g -fsanitize=address,undefined -I upstream/aar/include -I platform \
 *      -I platform/posix tests/platform/blockfs_test.c platform/posix/filecache.c platform/aar_prof.c -o /tmp/t && /tmp/t
 */
#include "../../platform/posix/blockfs.c"
#include <stdio.h>

#define SECTORS 5000u
static uint8_t store[SECTORS * 512u], model[SECTORS * 512u];
static unsigned reads, writes, read_sectors_n;
static int64_t bad = -1; /* a sector that cannot be read */
uint64_t aarpc_block_us, aarpc_block_bytes;

static int in_range(uint64_t s, uint32_t n) { return n >= 1 && n <= 256 && s + n <= SECTORS; }
int aar_block_read(int id, uint64_t s, uint32_t n, void *buf)
{
    (void)id;
    reads++;
    read_sectors_n += n;
    if (!in_range(s, n)) { printf("FAIL: read %u+%u\n", (unsigned)s, n); exit(1); }
    if (bad >= (int64_t)s && bad < (int64_t)(s + n)) return AAR_E_IO;
    memcpy(buf, store + s * 512, n * 512);
    return AAR_OK;
}
int aar_block_write(int id, uint64_t s, uint32_t n, const void *buf)
{
    (void)id;
    writes++;
    if (!in_range(s, n)) { printf("FAIL: write %u+%u\n", (unsigned)s, n); exit(1); }
    memcpy(store + s * 512, buf, n * 512);
    return AAR_OK;
}
int aar_block_open(const char *name, uint32_t mode, aar_block_info *i)
{
    (void)name; (void)mode;
    i->sector_count = SECTORS; i->sector_size = 512; i->max_sectors = 256;
    return 3;
}
int aar_block_close(int id) { (void)id; return AAR_OK; }
int aar_block_list(aar_block_info *o, uint32_t m, uint32_t *n) { (void)o; (void)m; *n = 0; return AAR_OK; }
uint64_t aar_time_us(void) { return 0; }
int aar_get_info(aar_info *i) { (void)i; return -1; }
int aarpc_amiga_path(const char *in, char *out, size_t n) { (void)in; (void)out; (void)n; return -1; }
int __real__open(const char *p, int f, ...) { (void)p; (void)f; return -1; }
int __real__close(int fd) { (void)fd; return -1; }
ssize_t __real__read(int fd, void *b, size_t n) { (void)fd; (void)b; (void)n; return -1; }
ssize_t __real__write(int fd, const void *b, size_t n) { (void)fd; (void)b; (void)n; return -1; }
off_t __real__lseek(int fd, off_t o, int w) { (void)fd; (void)o; (void)w; return -1; }
int __real__fstat(int fd, struct stat *s) { (void)fd; (void)s; return -1; }
int __real__stat(const char *p, struct stat *s) { (void)p; (void)s; return -1; }
int __real__isatty(int fd) { (void)fd; return 0; }
int __real_ftruncate(int fd, off_t n) { (void)fd; (void)n; return -1; }

static unsigned rnd(unsigned n) { static uint32_t x = 1; x = x * 1664525u + 1013904223u; return (x >> 8) % n; }
#define CHECK(c) do { if (!(c)) { printf("FAIL: line %d\n", __LINE__); return 1; } } while (0)

int main(void)
{
    static uint8_t buf[300 * 512];
    unsigned i, k;
    int fd;

    for (i = 0; i < sizeof store; i++) store[i] = model[i] = (uint8_t)rnd(256);
    fd = __wrap__open("BLOCK:T", O_RDWR, 0);
    CHECK(fd >= 0);

    /* 2 MB one sector at a time, with the seek DOSBox-X makes before each */
    for (i = 0; i < 4096; i++) {
        CHECK(__wrap__lseek(fd, (off_t)i * 512, SEEK_SET) == (off_t)i * 512);
        CHECK(__wrap__read(fd, buf, 512) == 512 && !memcmp(buf, model + i * 512, 512));
    }
    printf("2 MB in 512 byte reads: %u calls to the store\n", reads);
    CHECK(reads <= 40);

    /* reads that jump about bring in nothing extra */
    reads = read_sectors_n = 0;
    for (i = 0; i < 1000; i++) {
        __wrap__lseek(fd, (off_t)((i * 2741u) % SECTORS) * 512, SEEK_SET);
        CHECK(__wrap__read(fd, buf, 512) == 512);
    }
    printf("1000 scattered reads: %u calls, %u sectors\n", reads, read_sectors_n);
    CHECK(reads <= 1000 && read_sectors_n <= 1000);

    /* random mix, sequential stretches included, whole and partial sectors */
    for (i = 0; i < 200000; i++) {
        off_t pos = rnd(3) ? __wrap__lseek(fd, 0, SEEK_CUR) : (off_t)rnd(SECTORS) * 512 + (rnd(8) ? 0 : rnd(512));
        size_t n = rnd(4) ? 512 : (rnd(2) ? rnd(2000) + 1 : (rnd(40) + 1) * 512);
        size_t left;
        if (rnd(6) == 0) pos -= pos < 40 * 512 ? pos : (off_t)rnd(40) * 512;
        if ((size_t)pos >= sizeof store) pos = 0;
        left = sizeof store - (size_t)pos;
        if (rnd(500) == 0) n = 300 * 512;
        __wrap__lseek(fd, pos, SEEK_SET);
        if (rnd(4) == 0) {
            for (k = 0; k < n; k++) buf[k] = (uint8_t)rnd(256);
            CHECK(__wrap__write(fd, buf, n) == (ssize_t)(n < left ? n : left));
            memcpy(model + pos, buf, n < left ? n : left);
        } else {
            CHECK(__wrap__read(fd, buf, n) == (ssize_t)(n < left ? n : left));
            CHECK(!memcmp(buf, model + pos, n < left ? n : left));
        }
    }
    CHECK(!memcmp(store, model, sizeof store));

    /* an unreadable sector fails alone, not those read ahead of it */
    bad = 1010;
    for (i = 1000; i < 1020; i++) {
        __wrap__lseek(fd, (off_t)i * 512, SEEK_SET);
        CHECK(__wrap__read(fd, buf, 512) == (i == 1010 ? -1 : 512));
        CHECK(i == 1010 || !memcmp(buf, model + i * 512, 512));
    }
    CHECK(__wrap__close(fd) == 0);
    printf("PASS\n");
    return 0;
}
