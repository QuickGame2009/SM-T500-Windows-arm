@echo off
rem Doble clic: pone los drivers y reinicia.  Despues, doble clic otra vez: prueba el video.  Usa un Edge aparte: no toca el tuyo.
fltmc >nul 2>&1 || (powershell -NoProfile -Command "Start-Process -Verb RunAs -FilePath '%~f0'" & exit /b)
cd /d "%~dp0"
powershell -NoProfile -ExecutionPolicy Bypass -File video.ps1
pause
