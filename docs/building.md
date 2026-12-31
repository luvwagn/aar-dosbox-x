# Building and testing

All builds use the AAR host runner, which builds an AAR app as a native
program on top of the real SDL 2. Our own SDL (sdl-aar) runs above it with
every function renamed to `AARSDL_*`, so the two never clash.

Get the sources first:

```sh
git clone --recurse-submodules https://github.com/luvwagn/aar-dosbox-x
cd aar-dosbox-x
```

## Linux (x86-64)

```sh
sudo apt-get install cmake ninja-build python3 nasm libsdl2-dev
cmake -S . -B build/host -G Ninja
cmake --build build/host
ctest --test-dir build/host -L 'module|emulator|cpu' --output-on-failure
```

The `fuzz` tests compare the interpreter with the recompiler and are meant for
the ARM image. On x86-64 they fail: the recompiler there gives other results for
FPU instructions.

## 32-bit ARM under QEMU (the ZZ9000's instruction set)

The host runner on 32-bit ARM Linux reports the AAR A32 profile, and the
code-cache test runs real ARMv7 code. Needs an armhf SDL 2 (multiarch).

```sh
sudo dpkg --add-architecture armhf   # plus an armhf apt source on Ubuntu (ports.ubuntu.com)
sudo apt-get install gcc-arm-linux-gnueabihf g++-arm-linux-gnueabihf qemu-user libsdl2-dev:armhf
cmake -S . -B build/armhf -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/toolchain-armhf-linux.cmake
cmake --build build/armhf
ctest --test-dir build/armhf -L module --output-on-failure
```

QEMU user mode does not notice code rewritten through a second mapping, so
these tests set `AARPC_CODE_RWX=1` and the code cache uses one RWX view.
The dual-mapped path is covered by the x86-64 and Windows runs, and must be
signed off on the ZZ9000.

## Windows

### Native, with MSYS2 (recommended for daily work)

1. Install [MSYS2](https://www.msys2.org/) and open the **MSYS2 UCRT64** shell.
2. Install the tools:
   ```sh
   pacman -S --needed git mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-cmake \
       mingw-w64-ucrt-x86_64-ninja mingw-w64-ucrt-x86_64-SDL2 mingw-w64-ucrt-x86_64-python
   ```
3. Build and test, from the repository:
   ```sh
   cmake -S . -B build/win -G Ninja
   cmake --build build/win
   ctest --test-dir build/win -L module --output-on-failure
   ```

### Cross-compiled from Linux

```sh
sudo apt-get install mingw-w64
# SDL2-devel-2.32.10-mingw.tar.gz from https://github.com/libsdl-org/SDL/releases
cmake -S . -B build/win64 -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/toolchain-mingw64.cmake \
      -DSDL2_DIR=<SDL2-2.32.10>/x86_64-w64-mingw32/lib/cmake/SDL2
cmake --build build/win64
```

Put `SDL2.dll`, `build/win64/dosbox-x-aar.exe`, the test `.exe` files from
`build/win64/tests` and `tests/run_tests.bat` / `tests/run_dosbox.bat` in one
folder. `run_tests.bat` runs the module tests and the two DOSBox-X boot tests;
`run_dosbox.bat` starts DOSBox-X in a window.

## The Amiga image (ZZ9000, AAR A32 profile)

This needs what the AAR SDK image (`upstream/aar/docker/Dockerfile`) holds:
Arm GNU Toolchain 15.3.rel2 for `arm-none-eabi`, and a sysroot with PIC
newlib and the PIC C++ runtime built by the SDK's own scripts.

```sh
# Arm GNU Toolchain 15.3.rel2 from gitlab.arm.com (the Dockerfile has the URL
# and checksum), unpacked to $ARMTC; then the sysroot:
export PATH=$ARMTC/bin:$PATH
AAR_PROFILE=a32 AAR_SYSROOT=$PWD/sysroot-a32 sh upstream/aar/build_pic_newlib.sh
AAR_PROFILE=a32 AAR_SYSROOT_A32=$PWD/sysroot-a32 sh upstream/aar/build_pic_libstdcxx.sh

cmake -S . -B build/a32 -G Ninja -DAAR_TARGET=a32 \
      -DCMAKE_TOOLCHAIN_FILE=upstream/aar/cmake/aar-toolchain-a32.cmake \
      -DAAR_SYSROOT_A32=$PWD/sysroot-a32
cmake --build build/a32
```

The result is `build/a32/dosbox-x-aar.elf`; every image is run through the
SDK's `aar-check` as it links. The module tests build as images too
(`build/a32/tests/*.elf`). The sysroot takes about half an hour to build on
two cores, DOSBox-X itself about twenty minutes.

What the AAR C library lacks, `platform/posix` supplies for these builds only:
`<dirent.h>` on AAR's directory lists, `statvfs` on its volume information,
`<endian.h>`, `clock_gettime`, `<sys/un.h>` (no local sockets), `<dlfcn.h>`
(no shared libraries) and a few `unistd` calls. The working directory is
always the AAR root. `platform/dosbox-x/aar_image.h` is forced into
every DOSBox-X file of an image.

## Running the Amiga images under QEMU

`tests/image/image_loader.c` is a host-runner app for 32-bit ARM Linux that
loads a real AAR A32 image with the SDK's reference loader
(`upstream/aar/loader`) and enters it with the runner's function table, so the
exact file that goes to the card runs here under `qemu-arm`. Configure the
armhf build (above) with `-DAAR_A32_BUILD=<the A32 build directory>`, then:

```sh
ctest --test-dir build/armhf -L image --output-on-failure
```

runs the six module test images and two DOSBox-X boot tests (interpreter and
ARM recompiler) on the image. By hand:

```sh
mkdir -p run/c && cp -r build/a32/builtin run/
AARPC_CODE_RWX=1 qemu-arm -L /usr/arm-linux-gnueabihf build/armhf/tests/image_loader \
    --headless --no-gl --frames 300 --root run --dump-front run/frame.raw -- \
    build/a32/dosbox-x-aar -defaultconf -c "mount c c" -c "c:" -c "dir"
```

The image's heap is the loader's (`AAR_IMAGE_HEAP_MIB`, default 192, like
`MAXMEM=` under aar-run); the runner's own 8 MiB arena is too small for an
app whose `malloc` reaches the table. Paths are AAR paths, relative to
`--root`. The image's stderr arrives on the runner's stdout. What this does
not reproduce: the ZZ9000's timing, caches and memory limits, `aar.library`
and the transport, `aar-run`, and the entry state of spec 3.2.

## Running DOSBox-X on the host runner

```sh
build/host/dosbox-x-aar -- -defaultconf                 # window
build/host/dosbox-x-aar --headless --no-gl --frames 300 -- -defaultconf -c "dir"
```

Options before `--` are the host runner's (`--help` lists them); options after
it are DOSBox-X's. `AARPC_STATS=1` prints the recompiler's code-cache counters
at exit, and `AARSDL_TRACE=1` traces the SDL driver.

## Disk images in block stores (Amiga images)

An AAR block store is a disk image the platform keeps on its own storage: on
the ZZ9000, a file in `AAR/BLOCK` on the card's SD card (8.3 name, a whole
number of 512-byte sectors; copy one there on a PC, or make one with
`zz9k-blockstore CREATE <name> SIZE <n>M` on the Amiga). The sectors never
cross the Zorro bus. In an Amiga image, DOSBox-X opens a store by the path
`BLOCK:<name>`:

```
IMGMOUNT C BLOCK:FD14FULL.IMG -t hdd
BOOT C:
```

`platform/posix/blockfs.c` makes those paths files of the C library (the
link wraps its system calls), so DOSBox-X itself is unchanged. A store the
user protected, or one another app has open for writing, mounts read-only.
Stores of 2 GiB and more are refused for now (newlib's 32-bit `off_t`).
Under QEMU, give the runner `--block-dir <folder>`; `image_dosbox_block_test`
does this. Native host builds have no `BLOCK:` paths.

## Amiga folders as DOS drives

In an Amiga image, AAR file paths are AmigaDOS paths relative to the
launcher's root (aar-run: the Shell's current directory, or the drawer of
the image from Workbench). `MOUNT C games` mounts the drawer `games` there.
DOSBox-X's POSIX habits (`./`, `..`, trailing `/`, `/` after an empty
working directory) are turned into AmigaDOS paths first
(`platform/posix/amigapath.c`; the link wraps the C library calls that take
a path). A volume or assign path works too, `MOUNT C DH1:Games`, when aar-run
allows it: the word `ABS` on its command line, or the `ABS` ToolType on its
icon. The working directory stays at the root.

## Speed test

With NASM installed, the build assembles `AARBENCH.COM` (`tests/bench/aarbench.asm`)
into the build directory, and `ctest -L bench` runs it on DOSBox-X with
`cycles=max` (in an armhf build with `AAR_A32_BUILD`, also in the Amiga image
under QEMU, which measures QEMU). By hand, in DOSBox-X:

```
mount c <folder holding AARBENCH.COM>
c:
aarbench
```

Run it with `cycles=max`: with fixed cycles it measures that setting (at
`cycles=fixed 50000` it reports 49.9 MIPS). The memory and VGA tests copy in
dword loops rather than with `REP MOVSD`, which DOSBox-X charges so few
cycles that the automatic cycle setting overshoots and the emulated clock
falls behind real time.

## The DOSBox-X fork

`upstream/dosbox-x` is the `aar-main-ai` branch of
[github.com/luvwagn/dosbox-x](https://github.com/luvwagn/dosbox-x): upstream's
`main-ai` branch plus this port's changes. (`aar` is the first port, on an older
release, and is no longer used.)

To send a change as a pull request, see [CONTRIBUTING.md](../CONTRIBUTING.md). With
write access to the fork: edit and commit in `upstream/dosbox-x`, push the commit to
the fork, then commit the new submodule pointer here.

```sh
git -C upstream/dosbox-x push origin HEAD:aar-main-ai
git add upstream/dosbox-x && git commit
```

To build another checkout of DOSBox-X without touching the submodule, configure
with `-DDOSBOX_X_ROOT=<tree>`. [development-notes.md](development-notes.md)
has what we learned on the way.
