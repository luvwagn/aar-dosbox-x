# DOSBox-X for AAR

[DOSBox-X](https://github.com/joncampbell123/dosbox-x), the PC emulator for DOS
and Windows 3.x and 9x, running on the ARM processor of an MNT ZZ9000 card. The
Amiga supplies the screen, keyboard, mouse, sound, files and network; the
emulation itself runs on the card. It is an app for
[AAR](https://github.com/BlitterStudio/aar) (Amiga ARM Runtime) and is made for
the MNT ZZ9000.

**Status: preview.** It has been used mostly on one Amiga 3000 with a ZZ9000,
and parts of it were tested on an Amiga 4000.
Reports from other machines are welcome.

## What works

- DOS programs and games, with DOSBox-X's recompiler producing ARM code
- Windows 98 SE, installed from your own CD, with sound and network
- Sound Blaster and FM music through AHI
- Amiga drawers and volumes as DOS drives
- Disk images on the ZZ9000's SD card, read by the card itself
- A screen of its own, or a window on Workbench
- An NE2000 network card that uses the Amiga's TCP/IP stack

Measured on an Amiga 3000 with a ZZ9000 in December 2026, at the ARM's default
clock (about 667 MHz) except where noted:

| | |
|---|---|
| Doom, timedemo demo3, sound off, ARM set to 900 MHz (0.3.0) | 40 fps |
| Doom, the same at the default clock (0.2) | 28 fps |
| Doom, with music and effects (0.2) | 25 fps |
| Quake, first 127 frames of demo1 | 10 fps |
| Windows 98 SE, start to a complete desktop | about 1.5 minutes |

## Getting started

You need an Amiga with a ZZ9000, AmigaOS 3.x, PrismRTG or Picasso96, AHI, and ZZ9000
firmware and drivers v3.0.0-rc3 or later. Then follow
**[docs/getting-started.md](docs/getting-started.md)**, which goes from
installation to Windows 98. It also lists the public benchmarks used here, Doom
among them, with links and the results to expect.

No games, Windows files or ROMs are included.

## Known limits

- Disk images must be smaller than 2 GiB.
- When Windows is very busy, its clock can fall behind.
- `ping` from the emulated PC does not reach other machines. TCP and UDP do.
- Some programs depend on segment limit errors, which are off for speed; see
  [If something goes wrong](docs/getting-started.md#if-something-goes-wrong).

## The ARMv7 recompiler

DOSBox-X can translate x86 code into code for the processor it runs on. Its ARM
backend, by M-HT, was the starting point. For the ZZ9000's ARMv7 processor (a
Cortex-A9) this port extends it:

- **Flags in the generated code.** Conditional jumps, carries and most arithmetic
  use the ARM's own flags instead of calling C functions.
- **Floating point in hardware.** x87 instructions run in the ARM's VFP registers.
  This took Quake from 3.2 to 8.4 fps.
- **Memory and jumps without calls.** Ordinary memory accesses, and most ways from
  one translated block to the next, stay in the generated code.
- **Paging, for Windows.** A page fault in the middle of an instruction can be
  handled and the instruction run again, and code that is mapped at several
  addresses is found correctly.
- **More x86 instructions translated**, such as string compares and bit
  operations, which used to go to the interpreter.

Together with better control of the emulated speed, this took Doom from 18 to
28 fps (sound off).

The code is in the DOSBox-X fork, not in this repository: see
[`src/cpu/core_dynrec`](https://github.com/luvwagn/dosbox-x/tree/aar-main-ai/src/cpu/core_dynrec)
on the `aar-main-ai` branch, mainly `risc_armv4le-o3.h` and `dyn_fpu_vfp.h`. The
[development notes](docs/development-notes.md#recompiler) say how it works and
what is still slow, and `tests/fuzz` compares the recompiler with DOSBox-X's
interpreter.

## Building

[docs/building.md](docs/building.md) covers the Amiga image, and a build for
Linux or Windows that runs the same code on a PC for testing.

```sh
git clone --recurse-submodules https://github.com/luvwagn/aar-dosbox-x
```

| Path | Contents |
| --- | --- |
| `upstream/dosbox-x` | DOSBox-X: the `aar-main-ai` branch of the fork [luvwagn/dosbox-x](https://github.com/luvwagn/dosbox-x) |
| `upstream/SDL`, `upstream/aar` | SDL 2 and the AAR SDK, unmodified |
| `sdl-aar/` | SDL 2 drivers for AAR: video, events, audio, timer |
| `platform/` | What DOSBox-X needs from the Amiga side: code cache, files, disk images, network |
| `third_party/libslirp` | The network behind the NE2000 card |
| `dist/` | Start scripts and settings that go into a release |
| `tests/`, `tools/` | Tests, and build and measuring tools |

[docs/development-notes.md](docs/development-notes.md) has the findings behind the
port, and what is open.

## Reporting a problem

Open an issue here, not at DOSBox-X: this port has its own changes. Say which
Amiga, which ZZ9000 firmware and which release you use, and attach the log (take
`-nolog` out of the start script to see it).

## Contributing

Pull requests are welcome. [CONTRIBUTING.md](CONTRIBUTING.md) says which repository
and branch to use: `main` here, or `aar-main-ai` in the DOSBox-X fork.

## Credits and licence

DOSBox-X is by the DOSBox-X team, based on DOSBox by the DOSBox team. AAR and the
current ZZ9000 firmware are by MiDWaN (Dimitris Panokostas). This port is by
luVWagn (Brian King). Much of its code was written with AI assistance (Claude),
which is why the changes are offered to DOSBox-X's `main-ai` branch and not to
its `master`.

The port is free software under the GNU General Public License, version 2 or
later ([LICENSE](LICENSE)). Files that say otherwise keep their own licence;
[docs/third-party.md](docs/third-party.md) lists the parts by others.
