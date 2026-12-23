@echo off
rem Quita T500Gpu.  Windows se queda como antes.
fltmc >nul 2>&1 || (powershell -NoProfile -Command "Start-Process -Verb RunAs -FilePath '%~f0'" & exit /b)
cd /d "%~dp0"
T500Instalar.exe quitar ROOT\T500Gpu
rmdir /s /q "%SystemRoot%\T500Gpu" 2>nul
echo Quitado.
pause
