@echo off
rem Crea la tarea UsbRescan (SYSTEM, al arrancar) que lanza C:\usb-rescan.ps1 y la inicia ya.
schtasks /create /tn UsbRescan /sc onstart /ru SYSTEM /rl highest /f /tr "powershell -NoProfile -WindowStyle Hidden -ExecutionPolicy Bypass -File C:\usb-rescan.ps1"
schtasks /run /tn UsbRescan
pause
