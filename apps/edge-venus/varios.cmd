@echo off
rem Doble clic: prueba varios videos con Venus fuera de Edge.  No instala nada ni reinicia.
fltmc >nul 2>&1 || (powershell -NoProfile -Command "Start-Process -Verb RunAs -FilePath '%~f0'" & exit /b)
cd /d "%~dp0"
powershell -NoProfile -ExecutionPolicy Bypass -File varios.ps1
pause
