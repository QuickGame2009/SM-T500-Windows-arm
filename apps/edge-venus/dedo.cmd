@echo off
rem Doble clic: instala y reinicia.  Despues, doble clic otra vez: prueba.
fltmc >nul 2>&1 || (powershell -NoProfile -Command "Start-Process -Verb RunAs -FilePath '%~f0'" & exit /b)
cd /d "%~dp0"
powershell -NoProfile -ExecutionPolicy Bypass -File dedo.ps1
pause
