@echo off
rem Por si la prueba se corta: deja la pantalla de siempre.  Tambien se ejecuta sola al volver a encender.
fltmc >nul 2>&1 || (powershell -NoProfile -Command "Start-Process -Verb RunAs -FilePath '%~f0'" & exit /b)
cd /d "%~dp0"
powershell -NoProfile -ExecutionPolicy Bypass -File completa.ps1 -Quitar
pause
