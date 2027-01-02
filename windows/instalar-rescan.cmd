@echo off
rem Crea la tarea UsbRescan (SYSTEM, al arrancar) que lanza C:\usb-rescan.ps1 y la inicia ya.
rem Con bateria: permitir arrancar y seguir sin cargador, y sin limite de tiempo.
powershell -NoProfile -ExecutionPolicy Bypass -Command "$a=New-ScheduledTaskAction -Execute powershell.exe -Argument \"-NoProfile -WindowStyle Hidden -ExecutionPolicy Bypass -File C:\usb-rescan.ps1\"; $t=New-ScheduledTaskTrigger -AtStartup; $s=New-ScheduledTaskSettingsSet -AllowStartIfOnBatteries -DontStopIfGoingOnBatteries -ExecutionTimeLimit 0 -RestartCount 3 -RestartInterval (New-TimeSpan -Minutes 1); Register-ScheduledTask -TaskName UsbRescan -Action $a -Trigger $t -Settings $s -User SYSTEM -RunLevel Highest -Force | Out-Null; Start-ScheduledTask UsbRescan; Start-Sleep 3; Get-ScheduledTask UsbRescan | Select TaskName,State; Get-Content C:\Windows\usb-rescan.log -Tail 3"
pause
