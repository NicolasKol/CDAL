@echo off
rem Double-click this file to approve BSX Lua scripts that change the game. It shows each script
rem that needs approval (name, author, files, SHA-256) and asks before it writes anything.
title Approve BSX scripts
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0bsx-approve.ps1" %*
set rc=%errorlevel%
pause
exit /b %rc%
