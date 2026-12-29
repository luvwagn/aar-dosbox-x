#!/bin/sh
# Builds the PGTEST floppy: a minimal i486 Linux whose init is tests/linux/init.c,
# booted by syslinux, console on the first serial port, switched off through the
# APM BIOS when init is done (which ends DOSBox-X).
#   build.sh <Linux source tree (v6.1)> <work directory>   -> <work directory>/floppy.img
# With BUSYBOX=<a statically linked i386 busybox> it builds the BBTEST floppy
# instead (2.88 MB; init is tests/linux/bbinit.sh, a shell script of real programs).
# Needs gcc with -m32, make, flex, bison, bc, libelf, syslinux and mtools
# (and nasm, python3 and the 32-bit C library for BBTEST).
# With NET=1 or NET=web it builds the NETTEST floppy (nettest.c, with the NE2000
# driver; 2.88 MB, a Linux 6.8 tree works): run_nettest.py runs the first, the second is for the A3000.
set -eu
prog=init.c; web=
case "${NET:-}" in 1) prog=nettest.c;; web) prog=nettest.c; web=-DNETTEST_WEB;; esac
src=$1; work=$(mkdir -p "$2" && cd "$2" && pwd); here=$(cd "$(dirname "$0")" && pwd)
gcc -m32 -march=i486 -mno-sse -Os -static -nostdlib -ffreestanding -fno-pic -no-pie -fno-stack-protector \
    -fno-asynchronous-unwind-tables -Wall -Wextra -DPGTEST_ROUNDS="${PGTEST_ROUNDS:-2}" $web -o "$work/init" "$here/$prog"
printf 'dir /dev 755 0 0\nnod /dev/console 600 0 0 c 5 1\nfile /init %s/init 755 0 0\n' "$work" > "$work/initramfs.list"
size=1440; extra=; quiet=
if [ -n "${NET:-}" ]; then
    size=2880
    quiet=' ip=dhcp netdev=10,0x300,eth0'
    extra='CONFIG_KERNEL_XZ=y
CONFIG_NET=y
CONFIG_INET=y
# CONFIG_IPV6 is not set
CONFIG_IP_PNP=y
CONFIG_IP_PNP_DHCP=y
CONFIG_PACKET=y
CONFIG_NETDEVICES=y
CONFIG_ETHERNET=y
CONFIG_ISA=y
CONFIG_NET_VENDOR_8390=y
CONFIG_NE2000=y'
fi
if [ -n "${BUSYBOX:-}" ]; then
    # BBTEST: a static i386 BusyBox and tests/linux/bbinit.sh as init, on a 2.88 MB floppy
    printf 'dir /dev 755 0 0\nnod /dev/console 600 0 0 c 5 1\nnod /dev/null 666 0 0 c 1 3\nnod /dev/zero 666 0 0 c 1 5\ndir /bin 755 0 0\ndir /proc 755 0 0\ndir /tmp 777 0 0\nfile /bin/busybox %s 755 0 0\nslink /bin/sh busybox 777 0 0\nfile /init %s/bbinit.sh 755 0 0\n' "$BUSYBOX" "$here" > "$work/initramfs.list"
    # vm86test: a V86 monitor and its 16-bit program (the kernel gets VM86 support)
    nasm -f bin -o "$work/v86code.bin" "$here/v86code.asm"
    python3 -c "import sys; d=open(sys.argv[1],'rb').read(); print('static const unsigned char v86code[] = {' + ','.join(str(b) for b in d) + '};')" "$work/v86code.bin" > "$work/v86code.h"
    # ldttest: 16-bit protected-mode code in LDT segments; both in one program
    nasm -f bin -o "$work/p16code.bin" "$here/p16code.asm"
    python3 -c "import sys; d=open(sys.argv[1],'rb').read(); print('static const unsigned char p16code[] = {' + ','.join(str(b) for b in d) + '};')" "$work/p16code.bin" > "$work/p16code.h"
    opts="-m32 -march=i486 -mno-sse -O1 -fno-pic -I$work -Wall -Wextra -c"
    gcc $opts -Dmain=vm86_main -o "$work/vm86test.o" "$here/vm86test.c"
    gcc $opts -Dmain=ldt16_main -o "$work/ldttest.o" "$here/ldttest.c"
    gcc $opts -o "$work/modetests.o" "$here/modetests.c"
    gcc -m32 -static -no-pie -s -o "$work/modetests" "$work/modetests.o" "$work/vm86test.o" "$work/ldttest.o"
    printf 'file /bin/modetests %s/modetests 755 0 0\n' "$work" >> "$work/initramfs.list"
    size=2880
    quiet=' quiet'    # no kernel messages between the test's lines
    extra='CONFIG_BINFMT_SCRIPT=y
CONFIG_PROC_FS=y
CONFIG_MULTIUSER=y
CONFIG_FUTEX=y
CONFIG_POSIX_TIMERS=y
CONFIG_FILE_LOCKING=y
CONFIG_SHMEM=y
CONFIG_EPOLL=y
CONFIG_ADVISE_SYSCALLS=y
CONFIG_BASE_FULL=y
CONFIG_BUG=y
CONFIG_X86_LEGACY_VM86=y
CONFIG_X86_16BIT=y
CONFIG_MODIFY_LDT_SYSCALL=y'
fi
make -C "$src" ARCH=i386 O="$work/kbuild" tinyconfig > "$work/config.log" 2>&1
cat >> "$work/kbuild/.config" <<CFG
CONFIG_M486=y
CONFIG_PRINTK=y
CONFIG_EARLY_PRINTK=y
CONFIG_TTY=y
CONFIG_SERIAL_8250=y
CONFIG_SERIAL_8250_CONSOLE=y
CONFIG_BINFMT_ELF=y
CONFIG_BLK_DEV_INITRD=y
CONFIG_INITRAMFS_SOURCE="$work/initramfs.list"
$([ -n "${NET:-}" ] || echo CONFIG_KERNEL_GZIP=y)
CONFIG_PM=y
CONFIG_SUSPEND=y
CONFIG_PM_SLEEP=y
CONFIG_APM=y
$extra
CFG
make -C "$src" ARCH=i386 O="$work/kbuild" olddefconfig >> "$work/config.log" 2>&1
make -C "$src" ARCH=i386 O="$work/kbuild" -j"$(nproc)" bzImage > "$work/build.log" 2>&1
rm -f "$work/floppy.img"
dd if=/dev/zero of="$work/floppy.img" bs=1024 count=$size 2> /dev/null
mformat -i "$work/floppy.img" -f $size ::
syslinux --install "$work/floppy.img"
printf 'DEFAULT linux\nPROMPT 0\nLABEL linux\n  KERNEL bzimage\n  APPEND console=ttyS0,115200 earlyprintk=serial,ttyS0,115200 apm=power-off%s\n' "$quiet" > "$work/syslinux.cfg"
mcopy -i "$work/floppy.img" "$work/syslinux.cfg" ::syslinux.cfg
mcopy -i "$work/floppy.img" "$work/kbuild/arch/x86/boot/bzImage" ::bzimage
if [ -n "${BUSYBOX:-}" ]; then
    # the same floppy with "bbquick": only the two mode tests
    cp "$work/floppy.img" "$work/floppy-quick.img"
    sed 's/apm=power-off/apm=power-off bbquick/' "$work/syslinux.cfg" > "$work/syslinux-quick.cfg"
    mcopy -o -i "$work/floppy-quick.img" "$work/syslinux-quick.cfg" ::syslinux.cfg
fi
echo "$work/floppy.img"
