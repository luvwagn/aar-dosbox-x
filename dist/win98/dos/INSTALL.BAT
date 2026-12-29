@echo off
rem Run by 1-INSTALL.BAT inside DOSBox-X. Drive E is the "dos" folder.
if exist E:\STARTED.TXT goto second
imgmount C WIN98.IMG -t hdd
if not exist C:\NUL goto noimage
imgmount D WIN98SE.ISO -t iso
if not exist D:\WIN98\SETUP.EXE goto nocd
echo Copying the Windows files to C:\WIN98 (a few minutes)...
xcopy D:\WIN98 C:\WIN98 /I /E /Y
if not exist C:\WIN98\SETUP.EXE goto nocopy
echo started > E:\STARTED.TXT
C:
cd \WIN98
SETUP
goto end
:second
echo.
echo The first part of Setup is done, or was started before.
echo Type EXIT and run 2-WINDOWS.BAT.
echo To start all over: delete WIN98.IMG and dos\STARTED.TXT, then 1-INSTALL.BAT.
goto end
:noimage
echo WIN98.IMG did not mount.
goto end
:nocd
echo WIN98SE.ISO is not in this folder, or it has no WIN98\SETUP.EXE.
goto end
:nocopy
echo The Windows files were not copied.
:end
