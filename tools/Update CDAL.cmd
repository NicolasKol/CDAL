@echo off
rem Double-click this file after a game patch: it installs CDAL's data for your game version.
title CDAL data update
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0update-data.ps1" %*
set rc=%errorlevel%
rem 0 = done, 3 = the tool stopped and already said why. Anything else: PowerShell itself failed.
if not "%rc%"=="0" if not "%rc%"=="3" pause
exit /b %rc%
