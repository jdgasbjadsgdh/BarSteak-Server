@echo off
rem Removes BarSteak for Windows StarBreak (quit Steam first to restore its Launch Options).
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0install.ps1" -Uninstall -Sbpe "%~1"
pause
