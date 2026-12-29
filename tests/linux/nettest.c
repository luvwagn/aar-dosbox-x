/* NETTEST: the init of a minimal Linux that uses the NE2000 behind libslirp.
 *
 * The kernel gets its address by DHCP (ip=dhcp). This program asks the virtual
 * name server (10.0.2.3) for a name, fetches 4 MB from the PC that runs the
 * test (10.0.2.2:8099), sends 1 MB back, and makes 60 short connections. The
 * server is tests/linux/run_nettest.py, which also checks what it got.
 * With NETTEST_WEB (build.sh, NET=web) it needs no server and suits the A3000:
 * it looks up archive.ubuntu.com, fetches a 1.8 MB file from there that no
 * longer changes, and then 20 short answers.
 * Built like init.c (build.sh, NET=1). Never run it outside the emulated machine.
 */
typedef unsigned int u32;
typedef unsigned char u8;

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


static long sock(int call, long a, long b, long c, long d, long e, long f)
{
    long args[6] = {a, b, c, d, e, f};
    return sys(102, call, (long)args, 0, 0, 0, 0);
}
struct sa { unsigned short family, port; u32 addr; u8 zero[8]; };
#define PORT(p) (unsigned short)(((p) & 255) << 8 | (p) >> 8)
#define IP(a, b, c, d) ((u32)(a) | (u32)(b) << 8 | (u32)(c) << 16 | (u32)(d) << 24)
static u8 buf[65536];
static u32 now_ms(void) { long tv[2]; sys(78, (long)tv, 0, 0, 0, 0, 0); return (u32)(tv[0] * 1000 + tv[1] / 1000); }

static struct sa to = {2, PORT(8099), IP(10, 0, 2, 2), {0}};

static int dial(void)
{
    int s = (int)sock(1, 2, 1, 0, 0, 0, 0);
    long r = sock(3, s, (long)&to, sizeof to, 0, 0, 0);
    if (r != 0) {
        put_hex("connect ", (u32)r);
        sys(6, s, 0, 0, 0, 0, 0);
        return -1;
    }
    return s;
}

/* asks for a type A or 28 address of localtest.example, or of a name that does not exist */
static u32 ask(const char *label, const char *name, int type)
{
    static u8 q[512];
    struct sa to = {2, PORT(53), IP(10, 0, 2, 3), {0}};
    int s = (int)sock(1, 2, 2, 0, 0, 0, 0), n = 12, at = 12, i;
    long tv[2] = {20, 0}, r;
    for (i = 0; i < 512; i++) q[i] = 0;
    q[0] = 0x12; q[1] = 0x34; q[2] = 1; q[5] = 1;
    n = at + 1;
    for (i = 0;; i++) {
        if (name[i] == '.' || !name[i]) {
            q[at] = (u8)(n - at - 1);
            at = n++;
            if (!name[i]) break;
        } else {
            q[n++] = (u8)name[i];
        }
    }
    q[at] = 0; n = at + 1;
    q[n++] = 0; q[n++] = (u8)type; q[n++] = 0; q[n++] = 1;
    sock(14, s, 1, 20, (long)tv, 8, 0);          /* SO_RCVTIMEO */
    sock(3, s, (long)&to, sizeof to, 0, 0, 0);
    sock(9, s, (long)q, n, 0, 0, 0);
    r = sock(10, s, (long)buf, 512, 0, 0, 0);
    put(label);
    put_hex(" length ", (u32)r);
    if (r >= 12) {
        put_hex("  flags ", (u32)buf[2] << 8 | buf[3]);
        put_hex("  answers ", buf[7]);
        if (buf[7]) put_hex("  address ", (u32)buf[r - 4] << 24 | (u32)buf[r - 3] << 16 | (u32)buf[r - 2] << 8 | buf[r - 1]);
    }
    sys(6, s, 0, 0, 0, 0, 0);
    return r >= 12 && buf[7] ? *(u32 *)(buf + r - 4) : 0;
}

#ifdef NETTEST_WEB
/* one HTTP request; returns the bytes after the header and their sum */
static u32 web(const char *request, u32 *sum)
{
    u32 total = 0, end = 0;
    long r, i;
    int s = dial();
    *sum = 0;
    if (s < 0) return 0;
    sys_write(s, request, strlen_(request));
    while ((r = sys(3, s, (long)buf, sizeof buf, 0, 0, 0)) > 0)
        for (i = 0; i < r; i++) {
            if (end == 4) { *sum = *sum * 31 + buf[i]; total++; }
            else if (buf[i] == ((end & 1) ? '\n' : '\r')) end++;
            else end = buf[i] == '\r';
        }
    sys(6, s, 0, 0, 0, 0, 0);
    return total;
}

static void run(int argc)
{
    u32 t, sum, k, ok = 0;
    (void)argc;
    put("NET start\n");
    t = now_ms();
    to.port = PORT(80);
    to.addr = ask("name", "archive.ubuntu.com", 1);
    put_hex("name ms ", now_ms() - t);
    t = now_ms();
    put_hex("got bytes ", web("GET /ubuntu/dists/jammy/main/binary-amd64/Packages.gz HTTP/1.0\r\nHost: archive.ubuntu.com\r\n\r\n", &sum));
    put_hex("got sum ", sum);
    put_hex("get ms ", now_ms() - t);
    t = now_ms();
    for (k = 0; k < 20; k++)
        if (web("GET /ubuntu/dists/jammy/main/binary-amd64/Release HTTP/1.0\r\nHost: archive.ubuntu.com\r\n\r\n", &sum)) ok++;
    put_hex("short connections ", ok);
    put_hex("short ms ", now_ms() - t);
    put("NET end\n");
    for (k = 0; k < 2000; k++) sys_yield();
    sys_reboot(0x4321fedc);
    for (;;) sys_yield();
}
#else
static void run(int argc)
{
    u32 t, sum = 0, total = 0, k, ok = 0;
    long r;
    int s;
    (void)argc;
    put("NET start\n");
    ask("name", "localhost", 1);
    ask("type 28", "localhost", 28);
    ask("no name", "no.such.name.invalid", 1);
    t = now_ms();
    s = dial();
    if (s >= 0) {
        sys_write(s, "G", 1);
        while ((r = sys(3, s, (long)buf, sizeof buf, 0, 0, 0)) > 0) {
            long i;
            for (i = 0; i < r; i++) sum = sum * 31 + buf[i];
            total += (u32)r;
        }
        sys(6, s, 0, 0, 0, 0, 0);
    }
    put_hex("got bytes ", total);
    put_hex("got sum ", sum);
    put_hex("get ms ", now_ms() - t);
    t = now_ms();
    s = dial();
    if (s >= 0) {
        for (k = 0; k < sizeof buf; k++) buf[k] = (u8)(k * 7 + (k >> 8));
        buf[0] = 'P';
        for (k = 0; k < 16; k++) {
            u32 at = 0;
            while (at < sizeof buf && (r = sys_write(s, buf + at, sizeof buf - at)) > 0) at += (u32)r;
        }
        sock(13, s, 1, 0, 0, 0, 0);              /* shutdown: no more to send */
        r = sys(3, s, (long)buf, 8, 0, 0, 0);    /* the server's count */
        put_hex("sent, server got ", r == 4 ? *(u32 *)buf : 0xffffffffu);
        sys(6, s, 0, 0, 0, 0, 0);
    }
    put_hex("put ms ", now_ms() - t);
    t = now_ms();
    for (k = 0; k < 60; k++) {
        s = dial();
        if (s < 0) continue;
        sys_write(s, "E", 1);
        r = sys(3, s, (long)buf, 8, 0, 0, 0);
        if (r == 1 && buf[0] == 'e') ok++;
        sys(6, s, 0, 0, 0, 0, 0);
    }
    put_hex("short connections ", ok);
    put_hex("short ms ", now_ms() - t);
    put("NET end\n");
    for (k = 0; k < 2000; k++) sys_yield();
    sys_reboot(0x4321fedc);
    for (;;) sys_yield();
}

#endif

/* the kernel starts a program with argc, argv and the environment on the stack */
__asm__(".globl _start\n_start:\n\tmovl (%esp), %eax\n\tleal 4(%esp), %edx\n\tandl $-16, %esp\n\tpushl %edx\n\tpushl %eax\n\tcall run_entry\n");
void run_entry(int argc, char **argv) __attribute__((used));
void run_entry(int argc, char **argv)
{
    (void)argv;
    run(argc);
}
