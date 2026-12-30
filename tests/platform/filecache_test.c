/* filecache.c against files in memory: random reads, writes, seeks and truncations
 * through several descriptors of one file give the same bytes and positions as a
 * plain array, and small reads take few calls. Runs on the PC:
 *   cc -g -fsanitize=address,undefined -I upstream/aar/include -I platform -I platform/posix \
 *      tests/platform/filecache_test.c platform/aar_prof.c -o /tmp/t && /tmp/t
 */
#include "../../platform/posix/filecache.c"
#include <aar/app.h>
#include <stdio.h>

#define MAXSIZE 300000
#define FDS 6
/* two files, each with a "disk" (what the cache wrote) and a model */
static uint8_t disk[2][MAXSIZE], model[2][MAXSIZE], buf[MAXSIZE];
static int64_t dsize[2], msize[2];
static struct { int file, append; int64_t pos; } fds[FDS + 3];
static unsigned seeks, reads, writes;
static int full;                /* the disk takes no more */
static uint64_t now;
uint64_t aar_time_us(void) { return now; }
int aar_get_info(aar_info *i) { (void)i; return -1; }

int __real__close(int fd) { (void)fd; return 0; }
ssize_t __real__read(int fd, void *b, size_t n)
{
    const int f = fds[fd].file;
    int64_t left = dsize[f] - fds[fd].pos;
    reads++;
    if (left < 0) left = 0;
    if ((int64_t)n > left) n = (size_t)left;
    memcpy(b, disk[f] + fds[fd].pos, n);
    fds[fd].pos += (int64_t)n;
    return (ssize_t)n;
}
ssize_t __real__write(int fd, const void *b, size_t n)
{
    const int f = fds[fd].file;
    writes++;
    if (full) { errno = ENOSPC; return -1; }
    if (fds[fd].append) fds[fd].pos = dsize[f];
    memcpy(disk[f] + fds[fd].pos, b, n);
    fds[fd].pos += (int64_t)n;
    if (dsize[f] < fds[fd].pos) dsize[f] = fds[fd].pos;
    return (ssize_t)n;
}
/* As AmigaDOS: no position after the end. */
off_t __real__lseek(int fd, off_t o, int w)
{
    const int f = fds[fd].file;
    const int64_t to = (w == SEEK_SET ? 0 : w == SEEK_CUR ? fds[fd].pos : dsize[f]) + o;
    seeks++;
    if (to < 0 || to > dsize[f]) { errno = EINVAL; return -1; }
    fds[fd].pos = to;
    return (off_t)to;
}
int __real__fstat(int fd, struct stat *s) { s->st_size = (off_t)dsize[fds[fd].file]; return 0; }
int __real_ftruncate(int fd, off_t n)
{
    const int f = fds[fd].file;
    if (n > dsize[f]) memset(disk[f] + dsize[f], 0, (size_t)(n - dsize[f]));
    dsize[f] = n;
    return 0;
}

static unsigned rnd(unsigned n) { static uint32_t x = 7; x = x * 1664525u + 1013904223u; return (x >> 8) % n; }
#define CHECK(c) do { if (!(c)) { printf("FAIL: line %d, step %d\n", __LINE__, step); return 1; } } while (0)

static int random_run(int append_too)
{
    int64_t mpos[FDS + 3];
    int step = 0, fd, f;

    for (f = 0; f < 2; f++) {
        dsize[f] = msize[f] = 100000;
        for (int i = 0; i < 100000; i++) disk[f][i] = model[f][i] = (uint8_t)rnd(256);
    }
    for (fd = 3; fd < FDS + 3; fd++) {
        fds[fd].file = fd % 3 == 0;
        fds[fd].append = append_too && fd == 5;
        fds[fd].pos = mpos[fd] = fds[fd].append ? dsize[fds[fd].file] : 0;
        /* one file by two paths, in another case */
        aarpc_fc_opened(fd, fds[fd].file ? "Work:a/two.dat" : fd & 1 ? "c/ONE.DAT" : "Work:c/One.dat",
                        fds[fd].append ? O_RDWR | O_APPEND : O_RDWR);
        if (fd & 2) aarpc_file_write_behind(fd);
    }
    for (step = 0; step < 300000; step++) {
        fd = 3 + (int)rnd(FDS);
        f = fds[fd].file;
        size_t n = rnd(4) ? rnd(300) : rnd(4) ? rnd(9000) : rnd(90000);
        switch (rnd(12)) {
        case 0: case 1: case 2: case 3: {
            int64_t want = msize[f] - mpos[fd];
            if (want < 0) want = 0;
            if (want > (int64_t)n) want = (int64_t)n;
            CHECK(aarpc_fc_read(fd, buf, n) == want);
            CHECK(memcmp(buf, model[f] + mpos[fd], (size_t)want) == 0);
            mpos[fd] += want;
            break;
        }
        case 4: case 5: case 6: {
            int64_t at = fds[fd].append ? msize[f] : mpos[fd];
            if (n > 9000) n = rnd(9000);
            if (at + (int64_t)n > MAXSIZE || at > msize[f]) break;
            for (size_t i = 0; i < n; i++) buf[i] = (uint8_t)rnd(256);
            CHECK(aarpc_fc_write(fd, buf, n) == (ssize_t)n);
            if (!n) break;
            memcpy(model[f] + at, buf, n);
            mpos[fd] = at + (int64_t)n;
            if (msize[f] < mpos[fd]) msize[f] = mpos[fd];
            break;
        }
        case 7: case 8: case 9: {
            const int64_t to = rnd((unsigned)msize[f] + 200);
            const off_t r = aarpc_fc_lseek(fd, (off_t)to, SEEK_SET);
            CHECK(r == (to <= msize[f] ? to : to == mpos[fd] ? to : -1));
            if (r >= 0) mpos[fd] = to;
            break;
        }
        case 10: {
            const int64_t d = (int64_t)rnd(400) - 200;
            struct stat st;
            const off_t r = aarpc_fc_lseek(fd, (off_t)d, SEEK_CUR);
            if (mpos[fd] + d >= 0 && mpos[fd] + d <= msize[f]) { CHECK(r == mpos[fd] + d); }
            if (r >= 0) mpos[fd] = r;
            CHECK(aarpc_fc_lseek(fd, 0, SEEK_CUR) == mpos[fd]);
            if (rnd(4) == 0) { CHECK(aarpc_fc_fstat(fd, &st) == 0 && st.st_size == msize[f]); }
            break;
        }
        default:
            if (rnd(8) == 0) {
                CHECK(aarpc_fc_lseek(fd, 0, SEEK_END) == msize[f]);
                mpos[fd] = msize[f];
            } else if (rnd(40) == 0) {
                const int64_t to = rnd(200000);
                CHECK(__wrap_ftruncate(fd, (off_t)to) == 0);
                if (to > msize[f]) memset(model[f] + msize[f], 0, (size_t)(to - msize[f]));
                msize[f] = to;
                /* positions past the new end: start again */
                for (int o = 3; o < FDS + 3; o++)
                    if (fds[o].file == f && mpos[o] > to) { CHECK(aarpc_fc_lseek(o, 0, SEEK_SET) == 0); mpos[o] = 0; }
            } else if (rnd(8) == 0) {
                CHECK(aarpc_file_flush(fd) == 0);
            }
        }
    }
    for (fd = 3; fd < FDS + 3; fd++) CHECK(aarpc_fc_close(fd) == 0);
    for (f = 0; f < 2; f++) CHECK(dsize[f] == msize[f] && memcmp(disk[f], model[f], (size_t)msize[f]) == 0);
    CHECK(total == 0);
    return 0;
}

int main(void)
{
    int step = 0;

    if (random_run(0) || random_run(1)) return 1;

    /* 100000 bytes in reads of 100: 4, 8, 16, 32 KB, then the rest */
    fds[3].file = 0; fds[3].append = 0; fds[3].pos = 0; dsize[0] = 100000;
    aarpc_fc_opened(3, "x", O_RDWR);
    reads = seeks = writes = 0;
    while (aarpc_fc_read(3, buf, 100) == 100) step++;
    printf("%d small reads: %u calls, %u seeks\n", step, reads, seeks);
    CHECK(step == 1000 && reads <= 6 && seeks == 0);
    /* one large read is one call */
    CHECK(aarpc_fc_lseek(3, 1234, SEEK_SET) == 1234);
    reads = seeks = 0;
    CHECK(aarpc_fc_read(3, buf, 60000) == 60000);
    CHECK(reads <= 2 && memcmp(buf, disk[0] + 1234, 60000) == 0);
    /* small writes are put together, and a full disk is told */
    aarpc_file_write_behind(3);
    aarpc_fc_lseek(3, 0, SEEK_SET);
    writes = 0;
    for (step = 0; step < 1000; step++) CHECK(aarpc_fc_write(3, "0123456789", 10) == 10);
    printf("%d small writes: %u calls\n", step, writes);
    CHECK(writes <= 3);
    CHECK(aarpc_file_flush(3) == 0);
    full = 1;
    CHECK(aarpc_fc_write(3, "x", 1) == 1);
    CHECK(aarpc_file_flush(3) == -1 && errno == ENOSPC);
    CHECK(aarpc_fc_write(3, "x", 1) == 1);
    CHECK(aarpc_fc_close(3) == -1 && errno == ENOSPC);
    /* descriptors it does not know are passed on */
    fds[4].pos = 0;
    reads = 0;
    CHECK(aarpc_fc_read(4, buf, 1) == 1 && reads == 1);
    /* what stat found: for a second, and until something changes */
    {
        struct stat a, b;
        char name[20];
        int rc = 5;
        memset(&a, 0, sizeof a);
        a.st_size = 77;
        CHECK(!aarpc_sc_find("c", &b, &rc));
        aarpc_sc_add("c", &a, 0);
        errno = ENOENT; aarpc_sc_add("c/no", &a, -1);
        errno = EIO; aarpc_sc_add("c/err", &a, -1);
        CHECK(aarpc_sc_find("c", &b, &rc) && rc == 0 && b.st_size == 77);
        errno = 0;
        CHECK(aarpc_sc_find("c/no", &b, &rc) && rc == -1 && errno == ENOENT);
        CHECK(!aarpc_sc_find("c/err", &b, &rc));
        now += FOUND_US;
        CHECK(!aarpc_sc_find("c", &b, &rc));
        aarpc_sc_add("c", &a, 0);
        CHECK(aarpc_sc_find("c", &b, &rc) && found_count == 2);
        for (step = 0; step < 100; step++) {
            sprintf(name, "f%d", step);
            aarpc_sc_add(name, &a, 0);
            CHECK(aarpc_sc_find(name, &b, &rc) && found_count <= FOUND);
        }
        full = 0; fds[3].pos = 0; fds[3].file = 0;
        aarpc_fc_opened(3, "x", O_RDWR);
        CHECK(aarpc_fc_write(3, "x", 1) == 1 && !aarpc_sc_find(name, &b, &rc));
        aarpc_sc_add(name, &a, 0);
        CHECK(aarpc_fc_close(3) == 0 && !aarpc_sc_find(name, &b, &rc));
    }
    printf("filecache: ok\n");
    return 0;
}
