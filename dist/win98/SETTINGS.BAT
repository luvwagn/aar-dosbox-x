rem Finds DOSBox-X: unpacked in this folder first, then in C:\DOSBox-X.
rem Somewhere else? Put its path in the "rem set" line and remove that rem.
rem It must be a normal DOSBox-X build. The OSFREE builds have no built-in DOS.
set DOSBOXX=C:\DOSBox-X\dosbox-x.exe
if exist "C:\DOSBox-X\mingw-build\mingw\dosbox-x.exe" set DOSBOXX=C:\DOSBox-X\mingw-build\mingw\dosbox-x.exe
if exist "%~dp0mingw-build\mingw\dosbox-x.exe" set DOSBOXX=%~dp0mingw-build\mingw\dosbox-x.exe
rem set DOSBOXX=D:\Some\Folder\dosbox-x.exe
if not exist "%DOSBOXX%" echo DOSBox-X was not found. See SETTINGS.BAT.
