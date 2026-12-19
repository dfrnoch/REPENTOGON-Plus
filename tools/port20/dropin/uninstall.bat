@echo off
rem Remove REPENTOGON+ and restore the original game files
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0uninstall.ps1" %*
echo.
pause
