@echo off
rem SetupComplete.cmd - Windows lo ejecuta solo (como SYSTEM) al terminar la instalacion, antes del asistente
rem inicial.  Lo pone preparar-imagen en C:\Windows\Setup\Scripts.  Drivers, energia, actualizaciones y WinRE.
rem testsigning en todas las entradas del BCD (WinRE incluida) en cada arranque, por si Windows rehace la de WinRE (p. ej. al actualizar)
schtasks /create /tn "T500\BCD" /tr "C:\T500\bcd-testsigning.cmd" /sc onstart /ru SYSTEM /rl highest /f >nul
call C:\T500\primer-inicio.cmd
rem La instalacion va con la CPU en modo 3 (maximo, puesto por preparar-imagen); despues, modo 1 (normal).
reg add HKLM\SYSTEM\CurrentControlSet\Services\T500Plataforma\Parameters /v CpuModo /t REG_DWORD /d 5 /f >nul
call C:\T500\activar-winre.cmd /auto > C:\T500\activar-winre.log 2>&1
rem Al entrar el primer usuario: Bluetooth, microSD, sonido y Wi-Fi (necesitan verse: tardan unos minutos y dicen como ha ido)
if exist C:\T500\terminar-drivers.cmd powershell -NoProfile -Command "Register-ScheduledTask -TaskPath '\T500\' -TaskName 'Terminar drivers' -Force -Action (New-ScheduledTaskAction -Execute 'cmd.exe' -Argument '/c C:\T500\terminar-drivers.cmd') -Trigger (New-ScheduledTaskTrigger -AtLogOn) -Principal (New-ScheduledTaskPrincipal -GroupId 'S-1-5-32-544' -RunLevel Highest) -Settings (New-ScheduledTaskSettingsSet -AllowStartIfOnBatteries -DontStopIfGoingOnBatteries -StartWhenAvailable)" >> C:\T500\primer-inicio.log 2>&1
exit /b 0
