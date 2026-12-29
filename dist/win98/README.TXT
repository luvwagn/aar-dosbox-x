Windows 98 SE for DOSBox-X on the Amiga
=======================================

On the PC
1. Copy this folder to a local disk, for example C:\Win98 (a network drive
   works, but slowly). It needs about 2.5 GB of room.
2. Put your Windows 98 SE CD image in it, named WIN98SE.ISO.
3. Get DOSBox-X from exactly this address:
   https://github.com/joncampbell123/dosbox-x/releases/download/dosbox-x-v2026.12.01/dosbox-x-mingw64-2026.12.01-portable.zip
   and unpack it into this folder (you then have a mingw-build folder next to
   1-INSTALL.BAT). Do NOT take a file from the release called "osfree", even
   if the file's own name does not say so: those have no built-in DOS, and
   1-INSTALL.BAT needs it. win98.conf sets the DOS version itself (7.1).
   To use DOSBox-X from another place, change SETTINGS.BAT.
4. Run 1-INSTALL.BAT. It makes WIN98.IMG (1.5 GB, FAT16), copies the Windows
   files to it and starts Setup. Install to C:\WINDOWS. If Setup offers to
   convert to FAT32 or enable large disk support, say no.
5. When Setup restarts the PC you are back at a DOS prompt. Type EXIT, then
   run 2-WINDOWS.BAT. Later restarts carry on by themselves. If one does not,
   close DOSBox-X and run 2-WINDOWS.BAT again.
6. When the Windows desktop is up and settled: Start, Shut Down, Shut down.
   Then close DOSBox-X. Do not copy the image while Windows is running.
7. Keep a spare copy of WIN98.IMG.

Moving it to the Amiga
8. Copy WIN98.IMG to AAR/BLOCK on the ZZ9000's SD card, using the PC's card
   reader. Keep the name.
9. On the Amiga, in a Shell:  cd to the DOSBox-X drawer, then  execute Run-win98
   Windows gets a network card (NE2000, I/O 300, IRQ 10) that uses the
   Amiga's TCP/IP stack. It also starts when the Amiga is offline.

Starting over: delete WIN98.IMG and dos\STARTED.TXT, run 1-INSTALL.BAT.

win98.conf is for the PC, win98a.conf and Run-win98 are for the Amiga.
