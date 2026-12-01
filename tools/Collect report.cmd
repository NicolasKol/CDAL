@echo off
rem Double-click this file to collect a CDAL bug report into a zip on your Desktop.
title CDAL report tool
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0cdal-diagnostics.ps1" %*
set rc=%errorlevel%
rem 0 = done, 3 = the tool stopped and already said why. Anything else: PowerShell itself failed.
if not "%rc%"=="0" if not "%rc%"=="3" pause
exit /b %rc%
