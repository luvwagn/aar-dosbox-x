# Development notes

Findings that cost time and are worth knowing before changing something. The
measurements are from an Amiga 3000 with a ZZ9000, unless they say otherwise.

## Measuring

- Doom timedemo (`-timedemo demo3`, fps = 74690 / realtics) varies by 2 to 3% from
  run to run. One run cannot confirm a small gain.
- Compare speed with `segment limits=false` on both sides; the shipped settings have it.
- Counting ARM instructions under qemu-arm (`tools/qemu_doom_count.sh`) finds what the
  recompiler does, but sees neither idle time nor the cost of an instruction. Check
  every change on the card. The count of one image moved by up to 0.7% in a day: compare
  only runs made at the same time.
- `-aarprof` writes a profile by sections, `-aarstats` prints counters. For a hardware
  profile use `PROFILE=200 PROFILEFILE=RAM:x.prof` on the aar-run line and
  `aar-profile` from the AAR SDK with the image's `.elf`.
- `-aarremote=<prefix>` runs DOSBox-X with nobody at the machine: screenshots, key
  presses and mouse from a file (`platform/aar_remote.cpp`). A screenshot stops the
  machine for 1.4 s.
- Never read the Amiga's front screen from another program while DOSBox-X may open or close
  its screen: that crashed the machine. Use `-aarremote`.

| Doom build | fps, sound off |
|---|---|
| first port | 18.4 |
| cycles at 110% | 24.1 |
| inline flags in the ARMv7 recompiler | 25 |
| x87 in VFP registers, globals relative to the pc | 26 |
| own cycle control | 28 |

x87 in VFP registers took Quake from 3.2 to 8.4 fps.

## Recompiler

- Flags are inline (`DRC_INLINE_HOSTFLAGS` in `risc_armv4le-o3.h`): Jcc, SETcc and carries use
  the ARM's own flags while nothing emitted since changes them. Still calls: ADC/SBB of bytes
  and words, NEG, rotates, shifts by CL, SHLD/SHRD.
- The FPU (`dyn_fpu_vfp.h`): a block is translated for the current TOP, the rounding control
  and "PE is set"; ordinary doubles live in d8 to d15, and unusual cases run the common code.
  FILD m64, FLD/FSTP m80 and the transcendental functions are still calls.
- The code cache is 31 MB, because ARM branches reach 32. With 7 MB, Windows 98
  translated three times as many blocks. `-aarcache=<MB>` sets it.
- An image is position independent, so each global costs instructions to reach.
  `AAR_HIDDEN_DECLS` (pc-relative instead of through the GOT) made Doom 4% faster while it counts
  1.2% more instructions.
- Segment loads: the last 64 data descriptors are kept (`cpu.cpp`), which made 16-bit code in
  Windows faster in the emulator. Tests: `tests/cpu/segload.asm` and part K of PFTEST.
- REP INSW/OUTSW goes to the normal core word by word: about 1,250 ARM instructions a word. On the data port of an
  IDE disk the normal core copies up to the end of the page or data block in one go (`StrIdeRun`), about 40 a word.
- After changes, run `tests/fuzz` in the modes real, pm, pg and pf, and `fpufuzz.py` for the FPU.

## Time

- DOSBox-X's `cycles=max` cuts the cycles to a third after one pause of more than 15 ms. The port
  has its own control (`platform/aar_sched.h`, `-aarsched=0` is the old one). It halved the
  waiting while Windows starts.
- Guest time that is up to 200 ms late is made up for with fewer cycles per ms. Dropping it was
  heard as gaps in the sound and made the clock fall behind.
- `CLOCK_REALTIME` on AAR is a round trip to the Amiga (3 ms). Use the ARM's timer.
- Every call to the Amiga's TCP/IP stack is a round trip too, up to 120 ms, so the network polls
  only as often as the last poll allows.

## Pictures

- **`workbench window`.** AAR gives a window only RGB565 or BGRA8888 surfaces. The SDL driver keeps the
  8-bit framebuffer and converts changed rectangles through a 16-bit table while it copies them to the
  surface (`expand_row16`). AAR copies the surface to the window on the card only when it has the
  Workbench screen's pixel format, and shows that by giving it a second page: the driver tries 16-bit,
  then 32-bit, and remembers which. Otherwise the 68k moves the pixels. AAR cannot place or size
  the window, so it opens at 720x480 or more and stays open across mode changes. `AARSDL_NOWINDOW=1` acts
  as a Workbench screen that refuses. On the A3000 Doom's
  timedemo ran at 27.1 fps in a window and 28.0 on its own screen (two runs each, no sound), 2.4 against 0.6 ms
  of copying per frame. `-aarstats` says what was opened (`aarpc-display`). The mouse sends movements, not positions, as on a screen
  of its own: positions would stop at the screen's edge while a game has the mouse.
- `skip unchanged lines`: writes to video memory mark 4 KB pages, and lines in unmarked pages are
  skipped. New code that writes to `vga.mem.linear` directly must call `VGA_TrackWriteAll()`. When a
  picture looks wrong, `=check` compares all the same and logs `SKIPLINES`.
- `skip render if nothing changed` gains nothing in SVGA modes, where writes to video memory
  are not seen.

## Disk images

- Files on Amiga drives: each AAR file call is a round trip to the Amiga. On an A3000's hard disk a
  read takes about 3 ms plus 0.5 ms for each KB (1 KB calls: 300 KB/s, 64 KB calls: 2 MB/s), a
  seek 1 to 2 ms, and the C library's `fstat` is three seeks. stdio reads 1 KB at a time whatever was asked for,
  so in Amiga images `LocalFile` (mounted folders) uses `read`, `write` and `lseek` directly, and all
  files go through a cache below the C library, `platform/posix/filecache.c`: it keeps the
  position, reads ahead 4 to 64 KB in four places of a file, and puts `LocalFile`'s small writes together, 4 KB at most.
  Tests: `platform_filecache_test`, `image_dosbox_file_test`. On the A3000, start to first level: Doom 21.0 to
  12.5 s, Quake 23.6 to 14.4 s; 4 MB in a row from a disk image on the hard disk: 34 to 2.2 s of file calls.
- A DOS open asks for the same folder and file by path (`stat`, 4 to 9 ms each) up to four times. `filecache.c`
  remembers what `stat` found for a second; any change made through the image forgets it, a change from
  the Amiga side shows a second later at most. Doom 130 to 52 calls, 12.3 to 11.6 s; Quake 307 to 129, 14.5 to 12.9 s.
- DOSBox-X reads images one sector at a time. `platform/posix/blockfs.c` reads ahead, 4 to
  64 KB: 2.8 instead of 1.2 MB/s in sequence. The sectors of one
  IDE write command are written together.
- DOSBox-X imitates the seek times of a 5400 rpm disk. `hard disk instant mode=true` turns that off.
- Stores of 2 GiB and more are refused (32-bit `off_t`).

## Windows 98

- **Segment limits.** When a console opens, Windows sets the limit of the display driver's segments
  to 0 and relies on the fault to give the S3 chip back. With `segment limits=false` there was no
  fault, and Windows froze. A segment with limit 0 now gets a base where nothing is mapped, so an
  access faults. Not covered: SS, CS, and segments that are short but not empty. After a
  change to segments, open `command`, `ftp` and a console benchmark from a clean start.
- **Adding the network card** takes minutes because Windows checks signatures with a
  slow 16-bit unpacker. A mouse click on Next in that time starts a second list on top of the
  running installation, and SETUPX.DLL crashes. That is Windows, not the emulator.
- **Late sound driver.** Windows refills a DMA buffer after it was played and can be late while
  it starts; real cards then repeat old sound. The mixer waits up to 120 ms for the refill.
- After a restart Windows leaves the top of memory unmapped; the BIOS mirror must be put back.

## Open

- Keeping much-used blocks when the code cache fills, or smaller code per block.
- `pci bus master` for DMA in Windows is being evaluated.
- `machine=hercules` ends with a bus error under qemu-arm. Not tried on a ZZ9000.
- The x86-64 recompiler differs from the interpreter in x87 cases of the fuzz tests.
- The SDK's newer C library (API 0.9) collides with `platform/posix`; the port stays on 0.7, which
  runs on newer firmware.
