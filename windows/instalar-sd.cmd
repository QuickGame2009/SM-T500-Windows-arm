@echo off
rem Activa la ranura microSD en cada arranque.  En la tablet: clic derecho -> Ejecutar como administrador.
rem Necesita la UEFI con la microSD y T500Bt instalado.   instalar-sd.cmd quitar  = desactivarla.
fltmc >nul 2>&1 || (echo Hay que ejecutarlo como administrador. & pause & exit /b 1)
set "P=HKLM\SYSTEM\CurrentControlSet\Services\T500Bt\Parameters"
if /i "%~1"=="quitar" (
  schtasks /delete /tn T500-microSD /f
  reg add %P% /v MicroSd /t REG_DWORD /d 0 /f
  pause & exit /b 0
)
if not exist C:\T500 mkdir C:\T500
if /i not "%~dp0"=="C:\T500\" copy /y "%~dp0t500-sd.ps1" C:\T500\ >nul
if not exist C:\T500\t500-sd.ps1 (echo Falta t500-sd.ps1. & pause & exit /b 1)
powershell -NoProfile -ExecutionPolicy Bypass -Command "$a = New-ScheduledTaskAction -Execute powershell.exe -Argument '-NoProfile -ExecutionPolicy Bypass -File C:\T500\t500-sd.ps1'; $t = New-ScheduledTaskTrigger -AtStartup; $s = New-ScheduledTaskSettingsSet -AllowStartIfOnBatteries -DontStopIfGoingOnBatteries; Register-ScheduledTask -TaskName T500-microSD -Action $a -Trigger $t -Settings $s -User SYSTEM -RunLevel Highest -Force -ErrorAction Stop | Out-Null"
if errorlevel 1 (echo No se pudo crear la tarea. & pause & exit /b 1)
reg add %P% /v MicroSd /t REG_DWORD /d 2 /f
echo.
echo Listo.  Reinicia la tablet: la tarjeta tiene que aparecer sola en un minuto.
echo Mete y saca la tarjeta con la tablet APAGADA.
pause
