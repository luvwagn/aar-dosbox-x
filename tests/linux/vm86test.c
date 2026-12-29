/* vm86test: a virtual-8086 monitor, the way a DOS box works. Runs v86code.asm
 * in V86 mode with vm86(2): the kernel emulates PUSHF/POPF/CLI/STI, software
 * interrupts and trapped port I/O come back here. Prints what it counted and
 * the program's result, which are the same on every correct x86. Part of the
 * BBTEST floppy (tests/linux/build.sh with BUSYBOX=...). */
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <sys/vm86.h>
#include "v86code.h"

int main(void)
{
    unsigned char *mem = mmap((void *)0x10000, 0x20000, PROT_READ | PROT_WRITE | PROT_EXEC,
                              MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0);
    struct vm86plus_struct v;
    unsigned ints = 0, outs = 0, ins = 0, own = 0, outsum = 0, result = 0, sum = 0, i;
    int done = 0;

    if (mem == MAP_FAILED) { printf("vm86: mmap failed\n"); return 1; }
    memcpy(mem, v86code, sizeof(v86code));
    memset(&v, 0, sizeof(v));
    v.regs.cs = v.regs.ss = 0x1000;
    v.regs.esp = 0xf000;
    v.regs.eflags = 0x200;
    v.cpu_type = CPU_386;
    memset(&v.int_revectored, 0xff, sizeof(v.int_revectored));
    while (!done) {
        long r = syscall(SYS_vm86, VM86_ENTER, &v);
        unsigned char *ip = (unsigned char *)(v.regs.cs * 16 + (v.regs.eip & 0xffff));
        switch (VM86_TYPE(r)) {
        case VM86_INTx:
            if (VM86_ARG(r) == 0x60) {
                unsigned ax = v.regs.eax & 0xffff;
                ints++;
                ax = (((ax << 1) | (ax >> 15)) ^ ints) & 0xffff;
                v.regs.eax = (v.regs.eax & ~0xffffu) | ax;
            } else if (VM86_ARG(r) == 0x62) {
                /* what an interrupt handler that ends in IRET does: DX from the stack */
                unsigned short *sp = (unsigned short *)(v.regs.ss * 16 + (v.regs.esp & 0xffff));
                own++;
                v.regs.edx = (v.regs.edx & ~0xffffu) | ((sp[0] * 3u + own) & 0xffff);
            } else if (VM86_ARG(r) == 0x61) {
                result = v.regs.eax & 0xffff;
                done = 1;
            } else {
                printf("vm86: interrupt %x\n", (unsigned)VM86_ARG(r));
                return 1;
            }
            break;
        case VM86_UNKNOWN:      /* a general protection fault: port I/O, HLT */
            if (ip[0] == 0xe6) {
                outs++;
                outsum = outsum * 31 + (v.regs.eax & 0xff) + ip[1];
                v.regs.eip += 2;
            } else if (ip[0] == 0xe4) {
                ins++;
                v.regs.eax = (v.regs.eax & ~0xffu) | ((ins * 7 + ip[1]) & 0xff);
                v.regs.eip += 2;
            } else {
                printf("vm86: fault at %04x:%04x, opcode %02x\n", v.regs.cs, (unsigned)v.regs.eip, ip[0]);
                return 1;
            }
            break;
        case VM86_SIGNAL:
        case VM86_STI:
            break;
        default:
            printf("vm86: left with %lx\n", r);
            return 1;
        }
    }
    for (i = 0; i < 0x10000; i++)
        sum = sum * 33 + mem[i];
    printf("vm86: ints=%u own=%u outs=%u ins=%u outsum=%08x result=%04x ip=%04x sp=%04x flags=%03x mem=%08x\n",
           ints, own, outs, ins, outsum, result, (unsigned)(v.regs.eip & 0xffff), (unsigned)(v.regs.esp & 0xffff),
           (unsigned)(v.regs.eflags & 0xed5), sum);
    return 0;
}
