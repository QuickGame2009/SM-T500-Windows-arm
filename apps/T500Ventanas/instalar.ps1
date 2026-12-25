# Pone T500Ventanas y lo deja abierto siempre (tarea programada: al iniciar sesion y, si se cierra, otra vez).  No reinicia.
$ErrorActionPreference = 'Continue'
$aqui = $PSScriptRoot; $sal = "$aqui\resultado.txt"; $exe = "$env:windir\T500Gpu\T500Ventanas.exe"; $txt = "$env:LOCALAPPDATA\T500Ventanas.txt"
function Di($t) { Write-Host $t; Add-Content -Path $sal -Value $t -Encoding UTF8 }
Set-Content -Path $sal -Value "T500Ventanas, $(Get-Date -Format 'yyyy-MM-dd HH:mm')" -Encoding UTF8
Di "abiertos antes: $(@(Get-Process T500Ventanas -ErrorAction SilentlyContinue).Count)"
Di '==== lo que habia apuntado'; Get-Content $txt -ErrorAction SilentlyContinue | Select-Object -Last 40 | ForEach-Object { Di "  $_" }
Di '==== fallos que apunto Windows (5 horas)'
Get-WinEvent -FilterHashtable @{ LogName = 'Application', 'System'; StartTime = (Get-Date).AddHours(-5); Level = 1, 2, 3 } -ErrorAction SilentlyContinue | Where-Object { $_.Message -match 'T500|dwm\.exe|Pantalla SM' -or $_.ProviderName -match 'Display|Dwm|Desktop Window|Resource-Exhaustion|Kernel-Power|BugCheck|SystemErrorReporting' } | Select-Object -First 20 | ForEach-Object { $x = $_.Message -replace '\s+', ' '; Di ('  {0:HH:mm:ss} {1} {2}: {3}' -f $_.TimeCreated, $_.ProviderName, $_.Id, $x.Substring(0, [Math]::Min(450, $x.Length))) }
Di "encendida desde: $((Get-CimInstance Win32_OperatingSystem).LastBootUpTime)"; Get-ChildItem "$env:windir\Minidump\*.dmp", "$env:windir\MEMORY.DMP" -ErrorAction SilentlyContinue | Select-Object -Last 5 | ForEach-Object { Di "  volcado: $($_.Name) $($_.LastWriteTime)" }
foreach ($l in 'T500Completa.log', 'T500Display.log', 'T500Gpu.log') { Di "==== $l"; Get-Content "$env:windir\$l" -ErrorAction SilentlyContinue | Where-Object { $_ -notmatch 'imagen de Windows|fuera la memoria' } | Select-Object -Last 25 | ForEach-Object { Di "  $_" } }
if (Test-Path $exe) { & $exe /fuera; Start-Sleep 2 }
Get-Process T500Ventanas -ErrorAction SilentlyContinue | Stop-Process -Force; Start-Sleep 1
New-Item -ItemType Directory "$env:windir\T500Gpu" -Force | Out-Null
Copy-Item "$aqui\T500Ventanas.exe" $exe -Force; Unblock-File $exe
if ((Get-FileHash $exe).Hash -ne (Get-FileHash "$aqui\T500Ventanas.exe").Hash) { Di 'NO SE HA COPIADO. Mandame resultado.txt'; exit 1 }
Remove-ItemProperty 'HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Run' T500Ventanas -ErrorAction SilentlyContinue
$d = (New-ScheduledTaskTrigger -AtLogOn), (New-ScheduledTaskTrigger -Once -At (Get-Date).AddMinutes(1) -RepetitionInterval (New-TimeSpan -Minutes 2))
Register-ScheduledTask T500Ventanas -Force -Action (New-ScheduledTaskAction -Execute $exe) -Trigger $d -Principal (New-ScheduledTaskPrincipal -GroupId 'S-1-5-32-545' -RunLevel Limited) `
    -Settings (New-ScheduledTaskSettingsSet -AllowStartIfOnBatteries -DontStopIfGoingOnBatteries -ExecutionTimeLimit ([TimeSpan]::Zero) -MultipleInstances IgnoreNew -Priority 4) | Out-Null
Remove-Item $txt -ErrorAction SilentlyContinue
Start-ScheduledTask T500Ventanas; Start-Sleep 4
$n = @(Get-Process T500Ventanas -ErrorAction SilentlyContinue).Count; Di "abiertos ahora: $n (tienen que ser 2)"
if ($n -lt 2) { Di "tarea: $((Get-ScheduledTaskInfo T500Ventanas).LastTaskResult)"; Write-Host 'No se ha abierto. Mandame resultado.txt' -ForegroundColor Yellow; exit 1 }
Write-Host ''; Write-Host 'PUESTO. Ahora usa la tablet con normalidad 3 o 4 minutos: cambia de tamano con el dedo Edge (con YouTube) y tambien otras ventanas.' -ForegroundColor Green
Write-Host 'No cierres esta ventana.'; Read-Host 'Cuando acabes, vuelve aqui y pulsa Intro' | Out-Null
$e = Read-Host 'Edge: 1 = bien, 2 = mejor pero no del todo, 3 = igual que siempre, 4 = peor'; $o = Read-Host 'Las demas ventanas: 1 = bien, 2 = a golpes, 3 = con retraso'
Di "Edge: $e; las demas: $o; abiertos al acabar: $(@(Get-Process T500Ventanas -ErrorAction SilentlyContinue).Count)"
Di '==== T500Ventanas.txt'; Get-Content $txt -ErrorAction SilentlyContinue | Select-Object -Last 80 | ForEach-Object { Di "  $_" }
Write-Host 'HECHO. Mandame resultado.txt' -ForegroundColor Green
