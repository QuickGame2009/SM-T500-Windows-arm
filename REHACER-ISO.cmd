@echo off
rem Vuelve a crear la ISO de Windows 22631.7714 con lo ya descargado (la carpeta la dice origen.txt) y comprueba la version.  Doble clic.
net session >nul 2>&1 || (powershell -NoProfile -Command "Start-Process -Verb RunAs -FilePath '%~f0'" & exit /b)
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0scripts\rehacer-iso.ps1"
