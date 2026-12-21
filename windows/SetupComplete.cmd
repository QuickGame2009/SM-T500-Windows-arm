@echo off
rem SetupComplete.cmd - Windows lo ejecuta solo (como SYSTEM) al terminar la instalacion, antes del asistente
rem inicial.  Lo pone preparar-imagen en C:\Windows\Setup\Scripts.  Drivers, energia, actualizaciones y WinRE.
rem testsigning en todas las entradas del BCD (WinRE incluida) en cada arranque, por si Windows rehace la de WinRE (p. ej. al actualizar)
schtasks /create /tn "T500\BCD" /tr "C:\T500\bcd-testsigning.cmd" /sc onstart /ru SYSTEM /rl highest /f >nul
call C:\T500\primer-inicio.cmd
rem La instalacion va con la CPU en modo 3 (maximo, puesto por preparar-imagen); despues, modo 1 (normal).
reg add HKLM\SYSTEM\CurrentControlSet\Services\T500Plataforma\Parameters /v CpuModo /t REG_DWORD /d 1 /f >nul
call C:\T500\activar-winre.cmd /auto > C:\T500\activar-winre.log 2>&1
exit /b 0
