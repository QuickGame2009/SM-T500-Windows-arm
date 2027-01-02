@echo off
net session >nul 2>&1 || (powershell -NoProfile -Command "Start-Process -Verb RunAs '%~f0'" & exit /b)
set T500_SIN_PAUSA=1
reg add HKLM\SYSTEM\CurrentControlSet\Services\T500Wifi\Parameters /v Relevo /t REG_DWORD /d 1 /f >nul
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0grafica.ps1"
call "%~dp0drivers\instalar.cmd" T500Plataforma T500Wifi T500Dsp
echo.
echo No borres esta carpeta.  Hay que REINICIAR.  Al entrar en Windows termina solo: espera a que se cierren las ventanas.
set /p R=Cierra lo que tengas abierto.  Reinicio ahora? (S/N) 
if /i "%R%"=="S" shutdown /r /t 3
