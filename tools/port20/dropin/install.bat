@echo off
rem Install REPENTOGON+ into the Steam copy of The Binding of Isaac: Repentance+
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0install.ps1" %*
echo.
pause
