@echo off
rem Makes the 1.5 GB disk image and starts Windows 98 Setup.
cd /d "%~dp0"
call SETTINGS.BAT
if not exist WIN98SE.ISO echo Put your Windows 98 SE CD image here as WIN98SE.ISO first.& pause & exit /b
"%DOSBOXX%" -conf win98.conf -nopromptfolder -c "imgmake WIN98.IMG -t hd -size 1500 -fat 16" -c "mount e dos" -c "call e:\install.bat"
