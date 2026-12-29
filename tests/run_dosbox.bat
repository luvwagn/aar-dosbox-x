@echo off
rem Start DOSBox-X on the AAR host runner, with a window (2x scale).
rem Close the window, or type EXIT, to quit.
dosbox-x-aar.exe --scale 2 -- -defaultconf -nopromptfolder %*
