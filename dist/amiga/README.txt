DOSBox-X for AAR
================
A PC emulator (DOS, Windows 3.x and 9x) that runs on the ARM processor of a
ZZ9000 card in your Amiga.   https://github.com/luvwagn/aar-dosbox-x

The full guide, from installation to Windows 98, is Getting-started.guide
(open it with MultiView). Its newest version is at
https://github.com/luvwagn/aar-dosbox-x/blob/main/docs/getting-started.md

You need
  - an Amiga with an MNT ZZ9000 and AmigaOS 3.x
  - ZZ9000 firmware and drivers v3.0.0-rc3 or later, both from the same
    release. Their installer also puts aar-run in C: and aar.library in
    LIBS:. DOSBox-X needs both; they are not in this archive.
  - mmu.library 41 or later (MMULib on Aminet)
  - PrismRTG or Picasso96 for the display, AHI for sound
  - for a network in Windows: a TCP/IP stack with bsdsocket.library

Start
  Unpack with LhA; it makes the drawer DOSBox-X:
    lha x dosbox-x-aar-<version>.lha Work:
  Then open the drawer and double-click DOSBox-X. Or in a Shell:
    cd Work:DOSBox-X
    execute DOSBox-X
  Keep "builtin" beside dosbox-x-aar: it holds the programs of drive Z:.

Files
  dosbox-x-aar      the emulator
  DOSBox-X          start script
  dosbox-x.conf     settings; its last lines run at each start
  c                 becomes the PC's drive C:. Put DOS programs in it.
  Run-win98, win98a.conf, win98-pc
                    Windows 98 SE. You need your own Windows CD.
                    Begin with win98-pc/README.TXT.

Keys and leaving
  exit              at the DOS prompt ends DOSBox-X
  Ctrl+F10          captures the mouse, and lets it go again
  Ctrl+C            in the Shell that started it stops DOSBox-X

Start script
  aar-run takes AUDIO=, MAXMEM= and NET for itself, the rest goes to
  DOSBox-X. Without MAXMEM DOSBox-X cannot get its memory. The script sets
  "stack 32768" because aar-run needs it. Messages go to
  T:DOSBox-X.log and are shown only after an error. Take out -nolog to
  have DOSBox-X's own messages there too (slower).

Other drives
  mount d games              a drawer below this one
  mount d DH1:Games          any volume: needs ABS on the aar-run line
  imgmount c BLOCK:DISK.IMG -t hdd
                             a disk image in AAR/BLOCK on the ZZ9000's SD
                             card (8.3 name, smaller than 2 GiB)

Speed test
  aarbench                   at the C: prompt, about 10 seconds

Licences: see LICENSE and THIRD-PARTY.txt. The source code of this build is
named in SOURCE.txt. There is no warranty.
