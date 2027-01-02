@echo off
rem PROBAR.cmd - el microfono en Windows.  La primera vez instala y pide reiniciar; la segunda graba 3 segundos y los reproduce.
net session >nul 2>&1 || (powershell -NoProfile -Command "Start-Process -Verb RunAs '%~f0'" & exit /b)
if not exist "%~dp0drivers\T500Dsp\T500Dsp.sys" (echo Descomprime el zip entero antes de abrir esto. & pause & exit /b 1)
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0micro.ps1"
pause
