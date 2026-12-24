@echo off
rem Un minuto con la Adreno llevando tambien la pantalla; luego vuelve sola la de siempre.  Doble clic.
fltmc >nul 2>&1 || (powershell -NoProfile -Command "Start-Process -Verb RunAs -FilePath '%~f0'" & exit /b)
cd /d "%~dp0"
powershell -NoProfile -ExecutionPolicy Bypass -File completa.ps1
pause
