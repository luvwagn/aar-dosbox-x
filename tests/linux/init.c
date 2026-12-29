/* PGTEST: the init of a minimal Linux, as a test of an x86 emulator's paging.
 *
 * It needs nothing but the kernel (no C library; system calls by int 0x80)
 * and makes the kernel do what a CPU core finds hard: demand-zero pages,
 * copy-on-write after fork() in many processes at once, string instructions
 * and deep call chains that fault half-way, exec, write protection, and
 * processes that use the FPU and are switched while they do. Every result is
 * folded into checksums that it prints on the console; they are the same on
 * any correct i486 and do not depend on timing.
 *
 * Build (tests/linux/build.sh): gcc -m32 -march=i486 -Os -static -nostdlib
 * -ffreestanding -fno-pic -fno-stack-protector -o init init.c
 */
typedef unsigned int u32;
typedef unsigned char u8;

#ifndef PGTEST_ROUNDS
#define PGTEST_ROUNDS 2
#endif

static long sys(long n, long a, long b, long c, long d, long e, long f)
{
    long ret;
    /* ebp is the sixth argument: pass it through the stack */
    __asm__ volatile("pushl %%ebp\n\tmovl %[f], %%ebp\n\tint $0x80\n\tpopl %%ebp"
                     : "=a"(ret)
                     : "a"(n), "b"(a), "c"(b), "d"(c), "S"(d), "D"(e), [f] "m"(f)
                     : "memory", "cc");
    return ret;
}

#define sys_exit(c)        sys(1, (c), 0, 0, 0, 0, 0)
#define sys_fork()         sys(2, 0, 0, 0, 0, 0, 0)
#define sys_write(fd, p, n) sys(4, (fd), (long)(p), (n), 0, 0, 0)
#define sys_waitpid(p, s, o) sys(7, (p), (long)(s), (o), 0, 0, 0)
#define sys_execve(p, a, e) sys(11, (long)(p), (long)(a), (long)(e), 0, 0, 0)
#define sys_reboot(cmd)    sys(88, 0xfee1dead, 672274793, (cmd), 0, 0, 0)
#define sys_munmap(p, n)   sys(91, (long)(p), (n), 0, 0, 0, 0)
#define sys_mprotect(p, n, f) sys(125, (long)(p), (n), (f), 0, 0, 0)
#define sys_yield()        sys(158, 0, 0, 0, 0, 0, 0)
#define sys_mmap2(n)       ((u8 *)sys(192, 0, (n), 3, 0x22, -1, 0))  /* read|write, private|anonymous */

static u32 strlen_(const char *s)
{
    u32 n = 0;
    while (s[n])
        n++;
    return n;
}

static void put(const char *s)
{
    sys_write(1, s, strlen_(s));
}

static void put_hex(const char *name, u32 v)
{
    char buf[12];
    int i;
    put(name);
    for (i = 0; i < 8; i++) {
        u32 d = (v >> (28 - 4 * i)) & 15;
        buf[i] = (char)(d < 10 ? '0' + d : 'A' + d - 10);
    }
    buf[8] = '\n';
    buf[9] = 0;
    put(buf);
}

static u32 mix(u32 sum, u32 v)
{
    return ((sum << 5) | (sum >> 27)) ^ v;
}

static u32 checksum(const u8 *p, u32 n)
{
    u32 sum = 0, i;
    for (i = 0; i < n; i += 4)
        sum = mix(sum, *(const u32 *)(p + i));
    return sum;
}

static u32 wait_all(int n)
{
    u32 sum = 0;
    int i, status;
    /* in the order of the process ids, which is the order they were made in */
    for (i = 0; i < n; i++) {
        status = 0;
        sys_waitpid(-1, &status, 0);
        sum += (u32)status;         /* a sum: the order of the exits does not matter */
    }
    return sum;
}

/* A: pages that do not exist until they are touched */
static u32 test_demand(void)
{
    const u32 size = 2u << 20;
    u8 *p = sys_mmap2(size);
    u32 i, sum;
    for (i = 0; i < size; i += 4096 - 4)
        *(u32 *)(p + (i & ~3u)) = i * 2654435761u;
    sum = checksum(p, size);
    sys_munmap(p, size);
    return sum;
}

/* B: copy-on-write, in eight processes at once */
static u32 test_cow(void)
{
    const u32 size = 256u << 10;
    u8 *p = sys_mmap2(size);
    u32 i, sum = 0;
    int child;
    for (i = 0; i < size; i += 4)
        *(u32 *)(p + i) = (i + 0x9e3779b9u) * 2246822519u;
    for (child = 0; child < 8; child++) {
        if (sys_fork() == 0) {
            u32 mine;
            for (i = (u32)child * 4096; i < size; i += 8 * 4096) {
                p[i + (u32)child * 37] ^= (u8)(child + 1);
                sys_yield();
            }
            mine = checksum(p, size);
            sys_exit((int)((mine ^ (mine >> 8) ^ (mine >> 16)) & 0x7f));
        }
    }
    sum = wait_all(8);
    sum = mix(sum, checksum(p, size) + 1);  /* the parent's copy is as it was */
    sys_munmap(p, size);
    return sum;
}

/* C: string instructions into pages that are not there yet */
static u32 test_strings(void)
{
    const u32 size = 512u << 10;
    u8 *src = sys_mmap2(size), *dst = sys_mmap2(size);
    u32 i, sum, n;
    u8 *d, *s;
    for (i = 0; i < size; i += 4)
        *(u32 *)(src + i) = i * 0x01000193u;
    d = dst + 3;
    s = src + 1;
    n = size - 8;
    __asm__ volatile("cld\n\trep movsb" : "+D"(d), "+S"(s), "+c"(n) : : "memory");
    sum = checksum(dst, size);
    /* an overlapping copy within the destination, upwards by 4 KB less 5 */
    d = dst + 4091;
    s = dst;
    n = (size - 4096) / 4;
    __asm__ volatile("rep movsl" : "+D"(d), "+S"(s), "+c"(n) : : "memory");
    sum = mix(sum, checksum(dst, size));
    sys_munmap(dst, size);
    dst = sys_mmap2(size);
    d = dst + 2;
    n = (size - 4) / 2;
    __asm__ volatile("rep stosw" : "+D"(d), "+c"(n) : "a"(0x1234) : "memory");
    sum = mix(sum, checksum(dst, size));
    sys_munmap(dst, size);
    sys_munmap(src, size);
    return sum;
}

/* D: a stack that grows by faulting */
static u32 __attribute__((noinline)) deep(u32 depth, u32 v)
{
    volatile u32 pad[60];
    pad[depth % 60] = v;
    if (depth == 0)
        return v;
    return deep(depth - 1, v * 31 + depth) ^ pad[depth % 60];
}

/* E: write protection that comes and goes */
static u32 test_protect(void)
{
    const u32 size = 64u << 10;
    u8 *p = sys_mmap2(size);
    u32 i, sum = 0;
    for (i = 0; i < size; i += 4096)
        p[i] = (u8)(i >> 12);
    for (i = 0; i < 16; i++) {
        sys_mprotect(p, size, 1);       /* read only */
        sum = mix(sum, checksum(p, size));
        sys_mprotect(p, size, 3);
        p[i * 4096 + i] += (u8)(i + 1);
    }
    sum = mix(sum, checksum(p, size));
    sys_munmap(p, size);
    return sum;
}

/* F: four processes that use the FPU while the kernel switches between them */
static u32 test_fpu(void)
{
    int child;
    for (child = 0; child < 4; child++) {
        if (sys_fork() == 0) {
            volatile double x = 1.0 + child;
            double acc = 0.0;
            u32 i, bits;
            for (i = 1; i <= 20000; i++) {
                acc += x / (double)i;
                x = x * 1.0000001 + 0.5;
                if ((i & 255) == 0)
                    sys_yield();
            }
            bits = (u32)(long long)(acc * 1000.0);
            sys_exit((int)((bits ^ (bits >> 7) ^ (bits >> 14)) & 0x7f));
        }
    }
    return wait_all(4);
}

static void __attribute__((noreturn)) run(int argc)
{
    static char *const again[] = { "/init", "again", 0 };
    static char *const no_env[] = { 0 };
    u32 total = 0, v;
    int round;

    if (argc > 1) {         /* G: run by exec from the first one */
        v = deep(300, 7);
        sys_exit((int)((v ^ (v >> 9)) & 0x7f));
    }
    put("PGTEST start\n");
    for (round = 0; round < PGTEST_ROUNDS; round++) {
        v = test_demand();   put_hex("demand   ", v); total = mix(total, v);
        v = test_cow();      put_hex("cow      ", v); total = mix(total, v);
        v = test_strings();  put_hex("strings  ", v); total = mix(total, v);
        v = deep(3000, 1);   put_hex("stack    ", v); total = mix(total, v);
        v = test_protect();  put_hex("protect  ", v); total = mix(total, v);
        v = test_fpu();      put_hex("fpu      ", v); total = mix(total, v);
        if (sys_fork() == 0) {
            sys_execve(again[0], again, no_env);
            sys_exit(99);
        }
        v = wait_all(1);     put_hex("exec     ", v); total = mix(total, v);
    }
    put_hex("PGTEST done sum=", total);
    put("PGTEST end\n");
    for (round = 0; round < 2000; round++)  /* let the console finish the line */
        sys_yield();
    sys_reboot(0x4321fedc);     /* power off; a machine without that halts */
    for (;;)
        sys_yield();
}

/* the kernel starts a program with argc, argv and the environment on the stack */
__asm__(".globl _start\n_start:\n\tmovl (%esp), %eax\n\tleal 4(%esp), %edx\n\tandl $-16, %esp\n\tpushl %edx\n\tpushl %eax\n\tcall run_entry\n");
void run_entry(int argc, char **argv) __attribute__((used));
void run_entry(int argc, char **argv)
{
    (void)argv;
    run(argc);
}
