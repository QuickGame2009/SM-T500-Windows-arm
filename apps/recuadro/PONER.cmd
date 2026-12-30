@echo off
rem Recuadro al redimensionar, ventana entera al mover.  En la TABLET, doble clic.  No reinicia.  Se quita con QUITAR.cmd.
net session >nul 2>&1 || (powershell -NoProfile -Command "Start-Process -Verb RunAs '%~f0'" & exit /b)
set "D=%ProgramFiles%\T500Recuadro"
if not exist "%~dp0T500Recuadro.exe" (echo Descomprime el zip entero antes de abrir esto. & pause & exit /b 1)
if exist "%D%\T500Recuadro.exe" "%D%\T500Recuadro.exe" /fuera
if exist "%D%\T500Recuadro.exe" timeout /t 2 /nobreak >nul
if not exist "%D%" mkdir "%D%"
copy /y "%~dp0T500Recuadro.exe" "%D%\" >nul || (echo NO se ha podido copiar. & pause & exit /b 1)
powershell -NoProfile -Command "$e=$env:ProgramFiles+'\T500Recuadro\T500Recuadro.exe'; Unblock-File $e; Set-ItemProperty 'HKCU:\Control Panel\Desktop' DragFullWindows '1'; $s=New-ScheduledTaskSettingsSet -AllowStartIfOnBatteries -DontStopIfGoingOnBatteries -ExecutionTimeLimit ([TimeSpan]::Zero) -MultipleInstances IgnoreNew -Priority 4 -RestartCount 3 -RestartInterval (New-TimeSpan -Minutes 1); $u=[Security.Principal.WindowsIdentity]::GetCurrent().Name; Register-ScheduledTask T500Recuadro -Force -Action (New-ScheduledTaskAction -Execute $e) -Trigger (New-ScheduledTaskTrigger -AtLogOn -User $u) -Principal (New-ScheduledTaskPrincipal -UserId $u -LogonType Interactive -RunLevel Highest) -Settings $s | Out-Null; Start-ScheduledTask T500Recuadro; Start-Sleep 3; if(Get-Process T500Recuadro -ErrorAction SilentlyContinue){Write-Host 'PUESTO.  Pruebalo: redimensiona y mueve una ventana.' -ForegroundColor Green}else{Write-Host 'No se ha abierto.' -ForegroundColor Red}"
pause
