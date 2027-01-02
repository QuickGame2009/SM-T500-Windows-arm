@echo off
net session >nul 2>&1 || (powershell -NoProfile -Command "Start-Process -Verb RunAs '%~f0'" & exit /b)
reg add HKLM\SYSTEM\CurrentControlSet\Services\T500Wifi\Parameters /v Directa /t REG_DWORD /d 0 /f
echo Wi-Fi Direct quitado de Windows.  Hace falta reiniciar; el Wi-Fi normal queda como siempre.
set /p R=Reinicio ahora? (S/N) 
if /i "%R%"=="S" shutdown /r /t 3
