@echo off
rem SetupComplete.cmd - Windows lo ejecuta solo (como SYSTEM) al terminar la instalacion, antes del asistente
rem inicial.  Lo pone preparar-imagen en C:\Windows\Setup\Scripts.  Drivers, energia, actualizaciones y WinRE.
rem testsigning en todas las entradas del BCD (WinRE incluida) en cada arranque, por si Windows rehace la de WinRE (p. ej. al actualizar)
schtasks /create /tn "T500\BCD" /tr "C:\T500\bcd-testsigning.cmd" /sc onstart /ru SYSTEM /rl highest /f >nul
rem Primero el reloj: con una fecha anterior a los certificados Windows no acepta los drivers
if exist C:\T500\instalar-antes.ps1 powershell -NoProfile -ExecutionPolicy Bypass -File C:\T500\instalar-antes.ps1 -SoloHora > C:\T500\hora.log 2>&1
call C:\T500\primer-inicio.cmd
rem Los ciclos de la bateria que apunto Android, para el tope de carga (solo lee)
if exist C:\T500\T500Pmic\ciclos.ps1 powershell -NoProfile -ExecutionPolicy Bypass -File C:\T500\T500Pmic\ciclos.ps1 > C:\T500\ciclos.log 2>&1
rem DPS en un proceso suyo: con 3 GB compartia el de un servicio imprescindible y, si fallaba al apagar, salia CRITICAL_PROCESS_DIED
sc.exe config DPS type= own >nul
rem La instalacion va con la CPU en modo 3 (maximo, puesto por preparar-imagen); despues, modo 1 (normal).
reg add HKLM\SYSTEM\CurrentControlSet\Services\T500Plataforma\Parameters /v CpuModo /t REG_DWORD /d 5 /f >nul
rem El teclado tactil sale solo en la pantalla de inicio de sesion (para quitarlo: el mismo valor a 0)
reg add HKLM\SOFTWARE\Microsoft\Windows\CurrentVersion\Authentication\LogonUI /v ShowTabletKeyboard /t REG_DWORD /d 1 /f >nul
call C:\T500\activar-winre.cmd /auto > C:\T500\activar-winre.log 2>&1
if not exist C:\T500\terminar-drivers.cmd exit /b 0
powershell -NoProfile -Command "Register-ScheduledTask -TaskPath '\T500\' -TaskName 'Terminar drivers' -Force -Action (New-ScheduledTaskAction -Execute 'cmd.exe' -Argument '/c C:\T500\terminar-drivers.cmd') -Trigger (New-ScheduledTaskTrigger -AtLogOn) -Principal (New-ScheduledTaskPrincipal -GroupId 'S-1-5-32-544' -RunLevel Highest) -Settings (New-ScheduledTaskSettingsSet -AllowStartIfOnBatteries -DontStopIfGoingOnBatteries -StartWhenAvailable)" >> C:\T500\primer-inicio.log 2>&1
rem Wi-Fi, sonido, grafica, pantalla y video, con el firmware de la propia tablet.  Lo que falle se reintenta al entrar en Windows.
rem Cada uno con su tiempo maximo: aqui no hay nadie que conteste
powershell -NoProfile -ExecutionPolicy Bypass -File C:\T500\instalar-antes.ps1 > C:\T500\drivers.log 2>&1
exit /b 0
