@echo off
net session >nul 2>&1 || (powershell -NoProfile -Command "Start-Process -Verb RunAs '%~f0'" & exit /b)
set T500_SIN_PAUSA=1
call "%~dp0drivers\instalar.cmd" T500Wifi
echo.
echo No borres esta carpeta.  Al reiniciar y entrar en Windows, el Wi-Fi termina solo: su ventana tarda unos 5 minutos, no la cierres.
set /p R=Cierra lo que tengas abierto.  Reinicio ahora? (S/N) 
if /i "%R%"=="S" shutdown /r /t 3
