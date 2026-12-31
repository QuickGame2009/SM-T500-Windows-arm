@echo off
rem Pone las DLL de Direct3D que habia antes de instalar.
powershell -NoProfile -Command "Start-Process powershell -Verb RunAs -ArgumentList '-NoProfile -ExecutionPolicy Bypass -File \"%~dp0INSTALAR.ps1\" -Volver'"
