/* ldttest: 16-bit protected-mode code through LDT segments, as 16-bit Windows
 * programs run. Sets up 16-bit code, data, stack and extra segments with
 * modify_ldt(2), far-calls p16code.asm from 32-bit code, and makes a segment
 * present when the program's load of it faults. Prints a line that is the
 * same on every correct x86. Part of the BBTEST floppy. */
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <asm/ldt.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include "p16code.h"

#define SEL(n) ((unsigned short)((n) * 8 + 7))
enum { CODE = 1, DATA, STACK, EXTRA, CODE2, ABSENT };

struct { unsigned int off; unsigned short sel; } __attribute__((packed)) tgt = { 0, SEL(CODE) };
static unsigned char *seg[7];
static volatile unsigned faults;

static void set_ldt(int n, unsigned char *base, int code, int present)
{
    struct user_desc d;
    memset(&d, 0, sizeof(d));
    d.entry_number = n;
    d.base_addr = (unsigned long)base;
    d.limit = 0xffff;
    d.seg_32bit = 0;
    d.contents = code ? 2 : 0;
    d.seg_not_present = !present;
    d.useable = 1;
    if (syscall(SYS_modify_ldt, 1, &d, sizeof(d)) != 0) {
        printf("ldt16: modify_ldt failed\n");
        _exit(1);
    }
}

static void on_fault(int sig)
{
    (void)sig;
    if (++faults > 1000) _exit(2);
    set_ldt(ABSENT, seg[EXTRA], 0, 1);
}

static unsigned checksum(const unsigned char *p, unsigned n)
{
    unsigned s = 0, i;
    for (i = 0; i < n; i++) s = s * 33 + p[i];
    return s;
}

int main(void)
{
    static char altstack[16384];
    stack_t ss = { altstack, 0, sizeof(altstack) };
    struct sigaction sa;
    unsigned char *mem = mmap(0, 0x50000, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    unsigned i, entries;

    if (mem == MAP_FAILED) { printf("ldt16: mmap failed\n"); return 1; }
    seg[CODE] = mem; seg[DATA] = mem + 0x10000; seg[STACK] = mem + 0x20000; seg[EXTRA] = mem + 0x30000;
    seg[CODE2] = mem + 0x1000; seg[ABSENT] = seg[EXTRA];
    memcpy(seg[CODE], p16code, sizeof(p16code));
    for (i = 0; i < 256; i++) seg[DATA][0x100 + i] = (unsigned char)(i * 37 + 11);
    sigaltstack(&ss, 0);
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = on_fault;
    sa.sa_flags = SA_ONSTACK;
    sigaction(SIGSEGV, &sa, 0);
    sigaction(SIGBUS, &sa, 0);
    set_ldt(CODE, seg[CODE], 1, 1);
    set_ldt(DATA, seg[DATA], 0, 1);
    set_ldt(STACK, seg[STACK], 0, 1);
    set_ldt(EXTRA, seg[EXTRA], 0, 1);
    set_ldt(CODE2, seg[CODE2], 1, 1);
    for (entries = 0; entries < 40; entries++) {
        unsigned a = SEL(DATA), d = SEL(STACK), c = SEL(EXTRA), s = SEL(ABSENT), di = SEL(CODE2), b = 50 + entries;
        set_ldt(ABSENT, seg[EXTRA], 0, 0);
        __asm__ volatile("pushl %%ebp\n\tlcall *tgt\n\tpopl %%ebp"
                         : "+a"(a), "+d"(d), "+c"(c), "+S"(s), "+D"(di), "+b"(b) : : "memory", "cc");
    }
    printf("ldt16: entries=%u faults=%u sum=%08x data=%08x extra=%08x\n", entries, faults,
           *(unsigned *)(seg[DATA] + 16), checksum(seg[DATA] + 0x100, 0x100), checksum(seg[EXTRA] + 0x400, 0x100));
    return 0;
}
