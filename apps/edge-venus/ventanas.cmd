@echo off
rem Doble clic: mide, instala y reinicia.  Despues, doble clic otra vez.
fltmc >nul 2>&1 || (powershell -NoProfile -Command "Start-Process -Verb RunAs -FilePath '%~f0'" & exit /b)
cd /d "%~dp0"
powershell -NoProfile -ExecutionPolicy Bypass -File ventanas.ps1
pause
