@echo off
rem MIRAR-RECUADRO.cmd - en la TABLET, doble clic.  Mira por que no va el recuadro al redimensionar (T500Recuadro) y lo vuelve a abrir.
net session >nul 2>&1 || (powershell -NoProfile -Command "Start-Process -Verb RunAs '%~f0'" & exit /b)
powershell -NoProfile -ExecutionPolicy Bypass -Command "iex (([IO.File]::ReadAllText('%~f0') -split ('#P'+'S#'))[1])"
pause
exit /b
#PS#
$ErrorActionPreference = 'SilentlyContinue'; $n = 'T500Recuadro'; $e = "$env:ProgramFiles\$n\$n.exe"
$r = @("RECUADRO, $(Get-Date -Format 'yyyy-MM-dd HH:mm:ss'), encendida desde $((Get-CimInstance Win32_OperatingSystem).LastBootUpTime.ToString('HH:mm:ss'))")
$p = Get-Process $n; $t = Get-ScheduledTask $n; $i = $t | Get-ScheduledTaskInfo
$r += "programa: $(if (Test-Path $e) { (Get-FileHash $e).Hash.Substring(0, 12) } else { 'NO ESTA' }); abierto: $(if ($p) { 'si, desde ' + $p[0].StartTime.ToString('HH:mm:ss') + ', sesion ' + $p[0].SessionId } else { 'NO' })"
$r += "tarea: $(if ($t) { "$($t.State), ultima vez $($i.LastRunTime), resultado $('{0:X8}' -f $i.LastTaskResult), veces perdidas $($i.NumberOfMissedRuns)" } else { 'NO ESTA' })"
$r += "ventana entera al arrastrar: $((Get-ItemProperty 'HKCU:\Control Panel\Desktop').DragFullWindows)"
$r += Get-WinEvent -FilterHashtable @{ LogName = 'Application'; Id = 1000, 1002; StartTime = (Get-Date).AddDays(-1) } | Where-Object Message -match $n | Select-Object -First 3 | ForEach-Object { "$($_.TimeCreated) $($_.Message -replace '\s+', ' ')" }
if ($p) {
  Write-Host 'Sin cerrar esta ventana: deja la tablet girada como cuando falla y prueba 3 veces a redimensionar OTRA ventana.' -ForegroundColor Yellow
  Read-Host 'Cuando lo hayas hecho, pulsa Intro aqui' | Out-Null
  $f = "$env:ProgramFiles\$n\estado.txt"; Remove-Item $f; & $e /estado; Start-Sleep 2
  if (Test-Path $f) { $r += Get-Content $f } else { $r += 'sin estado: es la version de antes, pon la nueva con PONER.cmd' }
  & $e /fuera; Start-Sleep 3
}
if ($t) { Start-ScheduledTask $n; Start-Sleep 4 }
$b = [bool](Get-Process $n); $r += "despues de volver a abrirlo: $(if ($b) { 'abierto' } else { 'NO se abre' })"
$r | Write-Host; $z = Join-Path ([Environment]::GetFolderPath('Desktop')) 'recuadro.txt'; $r | Set-Content $z -Encoding UTF8
if ($b) { Write-Host 'Se ha vuelto a abrir. Prueba otra vez a redimensionar, sin girar: dime si ahora va.' -ForegroundColor Green } else { Write-Host 'Hay que volver a ponerlo: PONER.cmd, de esta misma carpeta.' -ForegroundColor Red }
Write-Host 'Manda una foto de esta ventana, o recuadro.txt, que esta en el Escritorio.'
