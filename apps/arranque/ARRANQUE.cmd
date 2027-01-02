@echo off
net session >nul 2>&1 || (powershell -NoProfile -Command "Start-Process -Verb RunAs '%~f0'" & exit /b)
bcdedit /set {current} bootlog yes
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0arranque.ps1"
pause
