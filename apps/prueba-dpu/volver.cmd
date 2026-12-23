@echo off
rem Quita los drivers de prueba sin reiniciar (reiniciar hace lo mismo).
fltmc >nul 2>&1 || (powershell -NoProfile -Command "Start-Process -Verb RunAs -FilePath '%~f0'" & exit /b)
cd /d "%~dp0"
prueba.exe volver
pause
