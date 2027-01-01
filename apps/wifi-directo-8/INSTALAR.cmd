@echo off
net session >nul 2>&1 || (powershell -NoProfile -Command "Start-Process -Verb RunAs '%~f0'" & exit /b)
set T500_SIN_PAUSA=1
set P=HKLM\SYSTEM\CurrentControlSet\Services\T500Wifi\Parameters
reg add %P% /v Directa /t REG_DWORD /d 1 /f >nul
reg add %P% /v Variante /t REG_DWORD /d 4 /f >nul
reg add %P% /v DirectaVa /t REG_DWORD /d 0 /f >nul
reg add %P% /v Relevo /t REG_DWORD /d 1 /f >nul
call "%~dp0drivers\instalar.cmd" T500Wifi
echo.
schtasks /query /tn T500Wifi-terminar >nul 2>&1 || (echo SIN REINICIAR: cuando el Wi-Fi se conecte, abre PROBAR.cmd. & pause & exit /b)
echo No borres esta carpeta.  Al reiniciar y entrar en Windows, el Wi-Fi termina solo: espera a que se cierre su ventana.
set /p R=Cierra lo que tengas abierto.  Reinicio ahora? (S/N) 
if /i "%R%"=="S" shutdown /r /t 3
