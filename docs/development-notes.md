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

- `skip unchanged lines`: writes to video memory mark 4 KB pages, and lines in unmarked pages are
  skipped. New code that writes to `vga.mem.linear` directly must call `VGA_TrackWriteAll()`. When a
  picture looks wrong, `=check` compares all the same and logs `SKIPLINES`.
- `skip render if nothing changed` gains nothing in SVGA modes, where writes to video memory
  are not seen.

## Disk images

- DOSBox-X reads images one sector at a time. `platform/posix/blockfs.c` reads ahead, 4 to
  64 KB: 2.8 instead of 1.2 MB/s in sequence. Writes are still one call per sector.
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
- Multi-sector writes, and `pci bus master` for DMA in Windows (not tried).
- Faster segment loads: a memo of the last 64 descriptors made 16-bit code in Windows
  faster in the emulator. Not in the image; the tests are `tests/cpu/segload.asm` and part K of PFTEST.
- `machine=hercules` ends with a bus error under qemu-arm. Not tried on a ZZ9000.
- The x86-64 recompiler differs from the interpreter in x87 cases of the fuzz tests.
- The SDK's newer C library (API 0.9) collides with `platform/posix`; the port stays on 0.7, which
  runs on newer firmware.
