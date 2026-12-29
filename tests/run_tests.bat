@echo off
rem Run the tests on Windows. Put this file, SDL2.dll, dosbox-x-aar.exe and
rem the test .exe files in one folder, then double-click it or run it in cmd.
rem Results also go to test_results.txt.
setlocal enabledelayedexpansion
set failed=0
set log=test_results.txt
echo dosbox-x-aar Windows test run > %log%

for %%t in (sdl_keymap_test sdl_video_test sdl_events_test sdl_timer_audio_test platform_codecache_test) do (
    call :run %%t.exe --headless --no-gl
)
call :run sdl_stop_test.exe --headless --no-gl --frames 3

rem Emulator tests: DOSBox-X boots, writes a file to C:, and exits on a stop request.
call :boot interpreter
call :boot dynamic -set "cpu core=dynamic"

echo.
if %failed%==0 (echo All tests passed.) else (echo %failed% test^(s^) failed. See %log%.)
echo.>> %log%
if %failed%==0 (echo All tests passed.>> %log%) else (echo %failed% test^(s^) failed.>> %log%)
pause
exit /b %failed%

:run
echo ---- %1>> %log%
%* >> %log% 2>&1
if errorlevel 1 (
    echo *** %1 FAILED
    echo *** %1 FAILED>> %log%
    set /a failed+=1
) else (
    echo     %1 passed
)
exit /b 0

:boot
set name=dosbox_boot_%1
set dir=%name%_c
if exist %dir% rmdir /s /q %dir%
mkdir %dir%
echo ---- %name%>> %log%
set AARPC_STATS=1
dosbox-x-aar.exe --headless --no-gl --frames 60 -- -defaultconf -nopromptfolder %2 %3 -c "mount c %dir%" -c "c:" -c "ver > out.txt" -c "echo BOOT-TEST-OK>> out.txt" > %name%.log 2>&1
set rc=!errorlevel!
set AARPC_STATS=
type %name%.log | findstr /B "aar-host: aarpc:" >> %log%
set ok=1
if not "!rc!"=="0" set ok=0
findstr /C:"BOOT-TEST-OK" %dir%\OUT.TXT >nul 2>&1 || set ok=0
findstr /C:"DOSBox-X version" %dir%\OUT.TXT >nul 2>&1 || set ok=0
if "%1"=="dynamic" (
    findstr /C:"rejected=0" %name%.log >nul 2>&1 || set ok=0
    findstr /C:"syncs=0 " %name%.log >nul 2>&1 && set ok=0
)
if "!ok!"=="1" (
    echo     %name% passed
) else (
    echo *** %name% FAILED
    echo *** %name% FAILED, exit code !rc!>> %log%
    set /a failed+=1
)
exit /b 0
