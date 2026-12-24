@echo off
rem Como probar-completa.cmd, pero apunta cada dibujo del escritorio, para ver donde desaparecen los iconos.  Doble clic.
fltmc >nul 2>&1 || (powershell -NoProfile -Command "Start-Process -Verb RunAs -FilePath '%~f0'" & exit /b)
cd /d "%~dp0"
powershell -NoProfile -ExecutionPolicy Bypass -File completa.ps1 -Traza
pause
