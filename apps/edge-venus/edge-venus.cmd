@echo off
rem Comprueba si Edge puede usar Venus con los descodificadores de Windows.  Doble clic.  Usa un Edge aparte: no toca el tuyo.
fltmc >nul 2>&1 || (powershell -NoProfile -Command "Start-Process -Verb RunAs -FilePath '%~f0'" & exit /b)
cd /d "%~dp0"
powershell -NoProfile -ExecutionPolicy Bypass -File edge-venus.ps1
pause
