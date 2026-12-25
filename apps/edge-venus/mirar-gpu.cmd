@echo off
rem Doble clic: pone la DLL y reinicia.  Despues, doble clic otra vez: mide.
fltmc >nul 2>&1 || (powershell -NoProfile -Command "Start-Process -Verb RunAs -FilePath '%~f0'" & exit /b)
cd /d "%~dp0"
powershell -NoProfile -ExecutionPolicy Bypass -File mirar-gpu.ps1
pause
