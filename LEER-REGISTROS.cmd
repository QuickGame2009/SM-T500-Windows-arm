@echo off
rem Con la tablet en TWRP: copia al PC los registros de la instalacion de Windows.  No borra nada.  Doble clic.
net session >nul 2>&1 || (powershell -NoProfile -Command "Start-Process -Verb RunAs -FilePath '%~f0'" & exit /b)
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0scripts\leer-registros.ps1"
