@echo off
rem Con la tablet en TWRP: pone la UEFI mas reciente de la carpeta binarios.  No toca Windows ni sus archivos.  Doble clic.
net session >nul 2>&1 || (powershell -NoProfile -Command "Start-Process -Verb RunAs -FilePath '%~f0'" & exit /b)
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0scripts\poner-uefi.ps1"
