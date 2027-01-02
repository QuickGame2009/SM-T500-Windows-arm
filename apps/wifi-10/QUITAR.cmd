@echo off
net session >nul 2>&1 || (powershell -NoProfile -Command "Start-Process -Verb RunAs -FilePath '%~f0'" & exit /b)
"%~dp0T500Instalar.exe" quitar ROOT\T500Wifi
echo.
echo El Wi-Fi esta quitado.  Reinicia la tablet.
pause
