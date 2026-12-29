@echo off
rem Mete en la imagen ya preparada los scripts de instalacion de esta carpeta.  Doble clic.  No toca la tablet.
net session >nul 2>&1 || (powershell -NoProfile -Command "Start-Process -Verb RunAs -FilePath '%~f0'" & exit /b)
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0scripts\corregir-imagen.ps1"
