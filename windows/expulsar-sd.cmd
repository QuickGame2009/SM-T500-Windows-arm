@echo off
rem Prepara la microSD para sacarla con la tablet encendida.  Como administrador.
fltmc >nul 2>&1 || (echo Hay que ejecutarlo como administrador. & pause & exit /b 1)
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0expulsar-sd.ps1"
pause
