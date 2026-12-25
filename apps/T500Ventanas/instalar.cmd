@echo off
rem Doble clic: pone T500Ventanas (que Edge no se quede atras del dedo al cambiarlo de tamano).  No reinicia.
fltmc >nul 2>&1 || (powershell -NoProfile -Command "Start-Process -Verb RunAs -FilePath '%~f0'" & exit /b)
cd /d "%~dp0"
powershell -NoProfile -ExecutionPolicy Bypass -File instalar.ps1
pause
