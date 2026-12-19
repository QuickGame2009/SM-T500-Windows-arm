@echo off
rem Uso:  windows\preparar-winre.cmd <letra de Windows de la tablet en modo disco>   p. ej.  windows\preparar-winre.cmd K
net session >nul 2>&1 || (echo Ejecuta esta consola como administrador & pause & exit /b 1)
if "%~1"=="" (echo Uso: %~nx0 ^<letra de Windows^> & exit /b 1)
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0preparar-winre.ps1" -Windows %1
