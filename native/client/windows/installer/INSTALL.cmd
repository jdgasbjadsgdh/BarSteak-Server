@echo off
rem BarSteak for Windows StarBreak. Optional: drag your SBPE folder onto this file.
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0install.ps1" -Sbpe "%~1"
pause
