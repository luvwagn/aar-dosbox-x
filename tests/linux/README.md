# PGTEST: a Linux that tests paging

`init.c` is the only program of a minimal i486 Linux. It makes the kernel
take page faults of every kind (demand-zero pages, copy-on-write in eight
processes at once, string instructions and deep call chains that fault
half-way, write protection, exec, FPU use across task switches) and prints
checksums on the serial console.

    tests/linux/build.sh <Linux v6.1 source tree> <work directory>
    tests/linux/run_pgtest.py <dosbox-x-aar> <work directory>/floppy.img 120
    AARPC_CODE_RWX=1 AAR_TEST_WRAPPER="qemu-arm -L /usr/arm-linux-gnueabihf" \
        tests/linux/run_pgtest.py <image_loader> <work directory>/floppy.img 420 --image <dosbox-x-aar image>

The kernel source is not part of this repository (it builds in about two
minutes: `tinyconfig` plus a serial console and the built-in initramfs), so
this is not one of the tests that `ctest` runs. `init` is meant for the
emulated machine only: it ends by asking the kernel to power off.

## Ending and timing a run

The kernel is built with APM, so `init` powers the machine off through
DOSBox-X's APM BIOS and the run ends by itself. For a run that measures the
processor core, build with more rounds (`PGTEST_ROUNDS=30 ./build.sh ...`) and
turn the emulated floppy speed off (`-set "dos floppy drive data rate
limit=0"`); otherwise almost all of the run is the boot loader waiting for the
floppy. Measured as ARM instructions under qemu (tools/qemu-plugin), 30 rounds:
normal core 98.2 billion, recompiler with paging 28.9 billion.

## BBTEST: a real userland

`BUSYBOX=<busybox> ./build.sh <linux> <work>` builds a 2.88 MB floppy whose
init is `bbinit.sh`: a shell script that runs some thirty jobs with real
programs (awk, sort, sed, gzip, bzip2, bc, sha256sum, forks, pipes, signals,
files) and prints an MD5 of each job's output. The busybox must be a
statically linked i386 one, for example BusyBox 1.36 built with
`CONFIG_STATIC=y` and `CONFIG_EXTRA_CFLAGS="-m32 -march=i486 -mno-sse"`,
`CONFIG_EXTRA_LDFLAGS="-m32"` (gcc-multilib). Run it with

    run_pgtest.py <dosbox-x-aar or image_loader> floppy.img 3000 [--image <image>] --busybox

The last two jobs are the program `modetests`:

- `modetests vm86` (vm86test.c, v86code.asm): a virtual-8086 monitor as a DOS
  box needs one. Its 16-bit program does arithmetic and string instructions,
  PUSHF/POPF/CLI/STI (emulated by the kernel after the fault), 4000 software
  interrupts and 8000 trapped port accesses that come back to the monitor.
- `modetests ldt16` (ldttest.c, p16code.asm): 16-bit protected-mode code in LDT
  segments, as 16-bit Windows programs run: a 16-bit stack segment, data and
  extra segments with their own bases, near and far calls between two code
  segments, BP frames, string instructions with overrides, segment register
  loads, 32-bit operands and addresses under prefixes, entered by a far call
  from 32-bit code 40 times; each time the load of a segment that is not
  present faults and the monitor's signal handler makes it present.

`bbquick` on the kernel command line (syslinux.cfg) runs only these two.

The lines are the same for the normal core and the recompiler of one host.
Between hosts the `awk-fp` line can differ: DOSBox-X computes with the host's
x87 on x86 and in double precision elsewhere.

Booting this userland found that DOSBox-X did not step over the ModR/M byte
of the multi-byte NOPs (0F 19..1F), so `endbr32` ran as STI and `nopl` as
whatever its operand bytes spelled; fixed in both cores.

## In the test suite

Configure the test build with `-DAAR_LINUX_FLOPPIES=<dir>` where `<dir>` holds
`pgtest.img` (the floppy of a plain `build.sh`), `bbtest.img` and
`bbtest-quick.img` (`floppy.img` and `floppy-quick.img` of a build with
`BUSYBOX=`). `ctest -L linux` then runs `image_linux_paging`,
`image_linux_modes` (both cores each) and `image_linux_busybox`. For the last
one make a reference once, with the image it is to be compared with:

    run_pgtest.py <image_loader> bbtest.img 3000 --image <image> --busybox --make-reference <dir>/bbtest.ref

and configure again; the test then runs the recompiler only.

On Ubuntu `gcc-multilib` (for the 32-bit programs on the floppies) and the
`arm-linux-gnueabihf` cross compiler do not install side by side: build the
floppies first, then put the cross compiler back.
