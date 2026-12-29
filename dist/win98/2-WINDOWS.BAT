@echo off
rem Carries on with Setup after its first restart, and starts Windows later.
cd /d "%~dp0"
call SETTINGS.BAT
"%DOSBOXX%" -conf win98.conf -nopromptfolder -c "imgmount c WIN98.IMG -t hdd" -c "imgmount d WIN98SE.ISO -t iso" -c "boot c:"
