@echo off
rem Deja la Adreno como tarjeta de pantalla, tambien al encender.  Se quita con quitar-completa.cmd.  Doble clic.
fltmc >nul 2>&1 || (powershell -NoProfile -Command "Start-Process -Verb RunAs -FilePath '%~f0'" & exit /b)
cd /d "%~dp0"
powershell -NoProfile -ExecutionPolicy Bypass -File completa.ps1 -Fija
pause
