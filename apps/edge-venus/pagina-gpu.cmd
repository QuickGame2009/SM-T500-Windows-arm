@echo off
rem Doble clic.  No instala nada ni reinicia.
fltmc >nul 2>&1 || (powershell -NoProfile -Command "Start-Process -Verb RunAs -FilePath '%~f0'" & exit /b)
cd /d "%~dp0"
powershell -NoProfile -ExecutionPolicy Bypass -File pagina-gpu.ps1
pause
