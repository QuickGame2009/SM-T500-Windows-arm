@echo off
rem Pone las DLL nuevas y prueba el video por la GPU, con y sin Edge.  Doble clic.  Usa un Edge aparte: no toca el tuyo.
fltmc >nul 2>&1 || (powershell -NoProfile -Command "Start-Process -Verb RunAs -FilePath '%~f0'" & exit /b)
cd /d "%~dp0"
powershell -NoProfile -ExecutionPolicy Bypass -File video.ps1
pause
