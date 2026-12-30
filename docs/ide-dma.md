# IDE DMA for Windows 98: under evaluation

Status: **not used and not recommended yet.** DOSBox-X can already do it, and it works in the
emulator, but it has not been run on an Amiga. This page collects what is known and what is left to do.

## Why

Windows 98 reads and writes the emulated IDE disk with PIO: one interrupt for each 512 byte sector,
and one 16-bit `IN` or `OUT` for each word. With DMA one command moves up to 128 KB, and the emulator copies
it straight to or from guest memory, with a single interrupt.

CrystalMark Retro 2.1.0, Disk test, under qemu-arm (`core=normal`, disk image in memory), one run each.
A sequential score of 10 is about 1 MB/s.

| | Seq. Read | Random Read | Seq. Write | Random Write |
|---|---|---|---|---|
| PIO, word by word | 27 | 17 | 31 | 9 |
| PIO in blocks, joined writes | 57 | 15 | 92 | 20 |
| The same with DMA | 464 | 47 | 799 | 47 |

These say how much work the emulator saves, not what an Amiga reaches: they contain no SD card and were
not made with the recompiler. On the ZZ9000 of an Amiga 3000 the SD card read 2.8 MB/s (4 MB in a
row, `tests/bench/dskspd.asm`), so sequential reads can hardly go beyond that. The
Disk test scored 6 / 4 / 3 / 2 there with word by word PIO, and 17 / 8 / 17 / 7 with the PIO improvements
(one run each). The mouse pointer was choppy during the test both times.

## How to turn it on

Work on a copy of the disk image.

1. In the configuration file:

   ```ini
   [ide, primary]
   pci bus master=piix4
   ```

2. Start Windows. It finds the controller, installs its own driver and wants to restart.
3. Device Manager, Disk drives, GENERIC IDE DISK, Settings: tick **DMA**, confirm the warning, and restart.
4. Check: the log has the line `IDE: bus master DMA in use on the primary channel`.

To go back, remove the line from the configuration file. In the emulator the same image then started
again with PIO (seen up to the desktop).

## What was checked in the emulator

- Windows starts, restarts and shuts down with DMA.
- 267 files copied with `xcopy32` are identical to the originals.
- CrystalMark's Disk test ends with scores.

## Open questions

- [ ] **The crash.** Windows stopped once with "fatal exception 0E at 0167:BFF72170", at the restart right after it had
      installed the controller's driver. The other starts with the driver were fine. The same exception at the same
      address was seen once before in a start *without* DMA, so DMA may not be the cause. Repeat steps 1 to 3
      from a fresh image several times, with and without `pci bus master`, and find out.
- [ ] Test with the recompiler (`core=dynamic`). DMA writes into memory that may hold translated code;
      `MEM_CodeWritten` is called for that, but no test covers it here.
- [ ] Measure on the Amiga: CrystalMark, the time to the desktop, and whether the mouse moves better during disk access.
- [ ] Sound: a 64 KB read of the SD card blocks for about 20 ms. Does the startup sound stay clean?
- [ ] An automatic test for bus master reads and writes, next to `tests/disk/idetest.asm`.
- [ ] CD-ROM: the same controller serves the secondary channel. Not tried.
- [ ] The copy loop in `IDEBusMaster::try_transfer` goes byte by byte through `phys_writeb`; whole pages could be copied.
- [ ] Decide: leave it off, describe it as an option, or make it part of the Windows 98 settings.
