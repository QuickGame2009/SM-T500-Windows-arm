@echo off
net session >nul 2>&1 || (powershell -NoProfile -Command "Start-Process -Verb RunAs '%~f0'" & exit /b)
set T500_SIN_PAUSA=1
call "%~dp0drivers\instalar.cmd" T500Wifi
reg add HKLM\SYSTEM\CurrentControlSet\Services\T500Wifi\Parameters /v Directa /t REG_DWORD /d 1 /f >nul
reg add HKLM\SYSTEM\CurrentControlSet\Services\T500Wifi\Parameters /v Variante /t REG_DWORD /d 4 /f >nul
reg add HKLM\SYSTEM\CurrentControlSet\Services\T500Wifi\Parameters /v DirectaVa /t REG_DWORD /d 0 /f >nul
echo.
echo No borres esta carpeta.  Al reiniciar y entrar en Windows, el Wi-Fi termina solo: espera a que se cierre su ventana.
set /p R=Cierra lo que tengas abierto.  Reinicio ahora? (S/N) 
if /i "%R%"=="S" shutdown /r /t 3
