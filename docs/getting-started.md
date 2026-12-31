# Getting started

## What you need

- An Amiga with an MNT ZZ9000 and AmigaOS 3.x. It has been used
  mostly on an Amiga 3000, and parts of it were tested on an Amiga 4000.
- ZZ9000 [firmware](https://github.com/BlitterStudio/zz9000-firmware/releases)
  and [drivers](https://github.com/BlitterStudio/zz9000-drivers/releases)
  **v3.0.0-rc3 or later**, both from the same release. Older ones refuse to
  start DOSBox-X. The driver installer also puts `aar-run` in `C:` and
  `aar.library` in `LIBS:`. They start DOSBox-X and are not in its archive.
- `mmu.library` 41 or later in `LIBS:`, which `aar.library` needs. It is in
  [MMULib](https://aminet.net/package/util/libs/MMULib) on Aminet.
- PrismRTG or Picasso96 for the display and AHI for sound.
- LhA, to unpack the archive.
- For a network in Windows: a TCP/IP stack with `bsdsocket.library`, such as
  Roadshow.

## Install

1. Download the release archive from this repository's Releases page.
2. Unpack it on the Amiga with LhA. This makes the drawer `Work:DOSBox-X`; any
   other place will do as well:

   ```
   lha x dosbox-x-aar-<version>.lha Work:
   ```

3. Keep the `builtin` drawer beside `dosbox-x-aar`. It holds the programs of the
   PC's drive Z:.

## First start

On Workbench, open the drawer and double-click `DOSBox-X`. Or in a Shell:

```
cd Work:DOSBox-X
execute DOSBox-X
```

A logo appears, then the DOS prompt `C:\>`. Loading takes some seconds. Drive C:
is the drawer `c`. Try the speed test, which takes about ten seconds:

```
aarbench
```

Type `exit` to leave. Ctrl+C in the Shell that started DOSBox-X also stops it.

## Your own programs

Copy a DOS program into the drawer `c`, for example to `c/GAMES/DOOM`. In
DOSBox-X:

```
cd \games\doom
doom
```

DOS sees names of up to 8 characters, a dot and 3 more.

A game that uses sound wants a Sound Blaster at address 220, IRQ 7, DMA 1.
Choose that in the game's setup program.

The mouse belongs to DOSBox-X while it is captured. A click captures it, and
**Ctrl+F10** captures it or lets it go.

To use another volume as a drive, add the word `ABS` after `dosbox-x-aar` on the
`aar-run` line in the start script. It allows DOSBox-X to leave its own drawer. Then, at the DOS
prompt:

```
mount d DH1:Games
```

## Things to try

These are the public programs this port was tested and tuned with. None of them
is in the release archive; download them from their own pages. The numbers are
from an Amiga 3000 with a ZZ9000 whose ARM runs at the default clock, about
667 MHz, except where noted.

### AARBENCH

Already on drive C:. Type `aarbench`. The first line, integer speed, was about
115 to 130 MIPS here.

### Doom and Quake: the DOS Benchmark Pack

The [DOS Benchmark Pack](https://philscomputerlab.com/dos-benchmark-pack.html)
from PhilsComputerLab has the shareware Doom, a Quake demo and a dozen older
benchmarks in one ZIP file, so it is the quickest start. Unpack it, on the Amiga
or on a PC, so that its `DOSBENCH.BAT` ends up as
`Work:DOSBox-X/c/DOSBENCH/DOSBENCH.BAT`.

Doom's timed demo, which takes about two minutes:

```
cd \dosbench\marks\dooms
doom -config max.cfg -timedemo demo3
```

At the end Doom prints a number of "realtics". 74690 divided by it is the frame
rate. Version 0.2 took 2650 to 2700 realtics here, 28 fps. With the ARM set to
900 MHz, 0.2 reached 37.5 fps and 0.3.0 39.9. `max.cfg` has the sound off.
To play Doom with sound, run `setup` in the same directory, choose Sound Blaster
for music and effects (address 220, IRQ 7, DMA 1), and start `doom`.

Quake's timed demo:

```
cd \dosbench\marks\quakes
quake +timedemo demo1 -nosound -nocdaudio
```

The result appears in Quake's console at the end. The first part of the demo runs
at about 10 fps here, so give it a few minutes.

`DOSBENCH.BAT` has a menu with all of them. Only Doom and Quake were used for
this port, so the others are untested.

### CrystalMark Retro, in Windows 98

[CrystalMark Retro](https://crystalmark.info/en/download/) measures processor,
disk and graphics under Windows. Take the "ZIP (9x)" download. To get it into
Windows, unpack it on a PC and make a CD image (ISO, with Joliet names) of the
folder, for example `cmretro.iso`. Put that in `Work:DOSBox-X`, and add this line
to `win98a.conf`, directly before the `boot` line:

```
imgmount d cmretro.iso -t iso -ide 2m
```

Windows then shows the CD as drive D:. Copy the folder to C: and start it there.

## Settings

`dosbox-x.conf` holds the settings, with a comment on each one that matters for
speed. The lines under `[autoexec]` run at every start. The options are
DOSBox-X's own; see the [DOSBox-X wiki](https://dosbox-x.com/wiki).

In the start script, `aar-run` takes these words for itself:

| Word | Meaning |
|---|---|
| `AUDIO=AHI` | sound through AHI |
| `MAXMEM=160` | memory for DOSBox-X in MB. Without it there is too little. 256 for a PC with 64 MB. |
| `NET` | allows the network |
| `ABS` | allows paths on other volumes |

Everything else on the line goes to DOSBox-X.

### In a window on Workbench

DOSBox-X has a screen of its own. With this under `[sdl]` in `dosbox-x.conf` it
opens in a window on the Workbench screen instead:

```
workbench window=true
```

**Help+F** (or F12+F) switches between the two while a program runs.

- The Workbench screen needs 16 or more bits per pixel, and room for the picture.
  Otherwise DOSBox-X uses its own screen.
- A window is slower, because each changed pixel is converted from 256 colours.
- The window is a little larger than most DOS pictures, with a black edge, so
  that it can stay open when a program changes the video mode. When a larger
  picture needs a new window, that one opens in the screen's corner.
- While the mouse is captured the pointer is hidden, but it still moves over the Workbench. A
  click that lands outside the window goes to the Workbench and lets the mouse go: click in the
  window and press Ctrl+F10 to go on.
- The close gadget ends DOSBox-X.

## Disk images

A disk image is fastest on the ZZ9000's SD card, where the card reads it without
the Amiga. Put it in the folder `AAR/BLOCK` with a name of 8 characters, a dot
and 3 more. It must be smaller than 2 GiB. Then, in DOSBox-X:

```
imgmount c BLOCK:DISK.IMG -t hdd
boot c:
```

## Windows 98 SE

You need your own Windows 98 SE CD and its product key. Windows is installed on
a PC, because that is much quicker, and then moved to the SD card:

1. Copy the drawer `win98-pc` to a Windows PC (or unpack the archive there, with
   7-Zip) and follow the `README.TXT` in it. The result is `WIN98.IMG`, 1.5 GB.
2. Copy `WIN98.IMG` to `AAR/BLOCK` on the ZZ9000's SD card, in the PC's card
   reader.
3. On the Amiga:

   ```
   cd Work:DOSBox-X
   execute Run-win98
   ```

   Or double-click `Run-win98` on Workbench.

The desktop is complete after about a minute and a half. Always leave with Start,
Shut Down. Stopping DOSBox-X while Windows runs can damage the image, so keep a
spare copy of it.

### Network

`Run-win98` gives Windows a network card and lets it use the Amiga's TCP/IP
stack. Windows has to be told about the card once:

1. Control Panel, Network, Add, Adapter, Add. Choose **NE2000 Compatible** and
   press OK.
2. **Now wait two minutes without touching anything.** Windows works without
   showing it, and a mouse click in this time can crash its installer.
3. Select the card, Properties, Resources: interrupt 10, address 300 to 31F.
4. OK, OK. Files are copied, and Windows restarts.

The address comes by itself (DHCP). Internet Explorer first asks about a modem;
in Internet Options, Connections, Setup, choose the connection through a local
area network.

## If something goes wrong

**An error appears and nothing starts.** Check that firmware and
drivers are v3.0.0-rc3 or later and from the same release. `aar-run`'s messages
are in `T:DOSBox-X.log` (`T:Run-win98.log` for Windows). To have DOSBox-X's own
messages there too, take `-nolog` out of the start script.

**`aar-run`: unknown command.** It is not in `C:`. Run the ZZ9000 driver installer
again and let it install `aar.library` and `aar-run`.

**`aar-run` asks for a larger stack.** Start it with the supplied script, or type
`stack 32768` first. An icon of your own for a script needs `C:IconX` as its
default tool and a stack of 32768.

**A program stops where it works on a real PC.** For speed, the settings leave
out the check of segment limits. Set `segment limits=true` under `[cpu]` in the
`.conf` file and try again. The default is about 7% faster in Doom.

**Windows crashes.** Set `core=normal` under `[cpu]` in `win98a.conf`. That is
slow, but if the crash is gone, the recompiler is at fault: please report it.

**The mouse pointer in Windows does not move.** Press Ctrl+F10.

**Slow.** Add `-aarprof` to the end of the `aar-run` line. When DOSBox-X ends it
writes `aarprof.txt`, which shows where the time went.
