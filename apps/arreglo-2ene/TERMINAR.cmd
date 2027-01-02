@echo off
rem Va dentro de la carpeta arreglo-panel, junto a INSTALAR.cmd.  Recoge los registros del atasco y termina sin el cambio en caliente.
net session >nul 2>&1 || (powershell -NoProfile -Command "Start-Process -Verb RunAs '%~f0'" & exit /b)
if not exist "%~dp0drivers\instalar.cmd" (echo Pon este fichero dentro de la carpeta arreglo-panel, junto a INSTALAR.cmd. & pause & exit /b 1)
set "R=%~dp0atasco"
md "%R%" 2>nul
for %%f in (T500Wifi.log T500Wifi-antes.log T500Wifi-relevo.log T500Dsp.log T500Plataforma.log) do copy /y "%SystemRoot%\%%f" "%R%\" >nul 2>&1
powershell -NoProfile -Command "Get-Content $env:windir\INF\setupapi.dev.log -Tail 1500 | Set-Content '%R%\setupapi.txt' -Encoding UTF8; Compress-Archive '%R%\*' '%~dp0atasco.zip' -Force"
reg add HKLM\SYSTEM\CurrentControlSet\Services\T500Wifi\Parameters /v Relevo /t REG_DWORD /d 0 /f >nul
set T500_SIN_PAUSA=1
call "%~dp0drivers\instalar.cmd" T500Wifi T500Dsp
echo.
echo Mandame atasco.zip, que esta en esta carpeta.  No la borres.
echo Hay que REINICIAR.  Al entrar en Windows termina solo: espera a que se cierren las ventanas.
set /p S=Reinicio ahora? (S/N) 
if /i "%S%"=="S" shutdown /r /t 3
