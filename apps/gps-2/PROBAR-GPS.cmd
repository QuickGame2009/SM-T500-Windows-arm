@echo off
title GPS en Windows
rem Sin permisos de administrador: la ubicacion se le pide a Windows como lo haria un programa cualquiera
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0gps.ps1"
pause
