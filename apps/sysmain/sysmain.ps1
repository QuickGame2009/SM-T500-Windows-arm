# SysMain gasta un nucleo entero los primeros minutos.  Le quita solo la precarga de programas (EnableSuperfetch = 0) y compara cuanto gasta.
# El servicio sigue en marcha, porque tambien lleva la compresion de memoria.  Si la compresion se apaga, lo deja como estaba.
param([switch]$Sigue, [switch]$Deshacer)
$ErrorActionPreference = 'Continue'
$aqui = $PSScriptRoot; $sal = "$aqui\resultado.txt"; $tarea = 'T500 SysMain'; $marca = 'HKLM:\SOFTWARE\T500'
$k = 'HKLM:\SYSTEM\CurrentControlSet\Control\Session Manager\Memory Management\PrefetchParameters'
function Di($x) { Write-Host $x; Add-Content $sal $x -Encoding UTF8 }
function Acaba($x, $c) { Add-Content $sal $x -Encoding UTF8; Write-Host $x -ForegroundColor $c; Write-Host 'Mandame resultado.txt.' -ForegroundColor Green; if ($Sigue) { [void](Read-Host 'Pulsa Intro para cerrar') }; exit }
function Vieja { $a = (Get-ItemProperty $marca -ErrorAction SilentlyContinue).SuperfetchAntes; if ($null -eq $a) { 3 } else { $a } }
function Encendida { ((Get-Date) - (Get-CimInstance Win32_OperatingSystem).LastBootUpTime).TotalSeconds }
function Gastado {       # segundos de procesador del svchost de SysMain desde que se encendio, y del hilo que mas lleva
  $s = Get-CimInstance Win32_Service -Filter "Name='SysMain'"; if (-not $s.ProcessId) { return $null }
  $p = Get-Process -Id $s.ProcessId -ErrorAction SilentlyContinue; $h = @($p.Threads | ForEach-Object { try { $_.TotalProcessorTime.TotalSeconds } catch { 0 } } | Sort-Object -Descending)
  [pscustomobject]@{ Total = $p.TotalProcessorTime.TotalSeconds; Hilo = $h[0]; Estado = $s.State }
}
function Estado {
  $g = Gastado; if ($g) { Di ('  a los {0:0} s de encender: el servicio lleva {1:0.0} s de procesador; su hilo que mas, {2:0.0} s ({3})' -f (Encendida), $g.Total, $g.Hilo, $g.Estado) } else { Di '  SysMain no esta en marcha' }
  $m = Get-MMAgent -ErrorAction SilentlyContinue; Di "  compresion de memoria $($m.MemoryCompression); precarga al abrir $($m.ApplicationLaunchPrefetching); juntar paginas $($m.PageCombining)"
  $c = Get-Process 'Memory Compression' -ErrorAction SilentlyContinue; $o = Get-CimInstance Win32_OperatingSystem
  Di "  memoria comprimida: $(if ($c) { "$([int]($c.WorkingSet64 / 1MB)) MB" } else { 'no se ve' }); libre $([int]($o.FreePhysicalMemory / 1KB)) MB; EnableSuperfetch $((Get-ItemProperty $k).EnableSuperfetch), EnablePrefetcher $((Get-ItemProperty $k).EnablePrefetcher)"
}
Unregister-ScheduledTask $tarea -Confirm:$false -ErrorAction SilentlyContinue
if ($Deshacer) { Set-ItemProperty $k EnableSuperfetch (Vieja) -Type DWord; Remove-ItemProperty $marca SuperfetchAntes -ErrorAction SilentlyContinue; Write-Host 'Como estaba.  Vale desde el proximo reinicio.' -ForegroundColor Green; exit }
if (-not $Sigue) {
  Set-Content $sal "SYSMAIN, $(Get-Date -Format 'yyyy-MM-dd HH:mm')" -Encoding UTF8
  Write-Host 'Al acabar se reinicia una vez.  Guarda tus cosas.' -ForegroundColor Yellow; [void](Read-Host 'Pulsa Intro para empezar')
  Di '######## ANTES'; Estado
  Get-ChildItem "$env:windir\Prefetch\Ag*", "$env:windir\Prefetch\*.db" -ErrorAction SilentlyContinue | Sort-Object Name -Unique | ForEach-Object { Di "  $($_.Name), $([int]($_.Length / 1KB)) KB, $($_.LastWriteTime.ToString('dd-MM-yyyy HH:mm'))" }
  if (-not (Test-Path $marca)) { New-Item $marca | Out-Null }
  $a = (Get-ItemProperty $k).EnableSuperfetch; if ($a -ne 0 -or $null -eq (Get-ItemProperty $marca).SuperfetchAntes) { Set-ItemProperty $marca SuperfetchAntes $(if ($null -eq $a) { 3 } else { $a }) -Type DWord }
  Set-ItemProperty $k EnableSuperfetch 0 -Type DWord
  $q = New-ScheduledTaskAction -Execute 'powershell.exe' -Argument "-NoProfile -ExecutionPolicy Bypass -File `"$PSCommandPath`" -Sigue"
  $aj = New-ScheduledTaskSettingsSet -AllowStartIfOnBatteries -DontStopIfGoingOnBatteries -StartWhenAvailable; $yo = [Security.Principal.WindowsIdentity]::GetCurrent().Name
  Register-ScheduledTask $tarea -Action $q -Settings $aj -Trigger (New-ScheduledTaskTrigger -AtLogOn -User $yo) -Principal (New-ScheduledTaskPrincipal -UserId $yo -LogonType Interactive -RunLevel Highest) -Force -ErrorAction SilentlyContinue | Out-Null
  Write-Host 'Entra en Windows nada mas encender: se mide solo, unos 5 minutos.  No borres esta carpeta.' -ForegroundColor Yellow
  [void](Read-Host 'Pulsa Intro para reiniciar'); shutdown /r /t 3; exit
}
Di "######## DESPUES, $(Get-Date -Format 'HH:mm')"
Write-Host 'Midiendo hasta los 5 minutos de encendida.  Puedes usarla mientras.' -ForegroundColor Yellow
Estado
$n = 0; while ((Encendida) -lt 300 -and $n++ -lt 40) { Start-Sleep 15; $g = Gastado; if ($g) { Di ('  {0:0} s: {1:0.0} s, hilo {2:0.0} s' -f (Encendida), $g.Total, $g.Hilo) } }
Estado
if (-not (Get-MMAgent -ErrorAction SilentlyContinue).MemoryCompression) { Set-ItemProperty $k EnableSuperfetch (Vieja) -Type DWord; Acaba 'La compresion de memoria se ha apagado: lo he dejado como estaba.  Reinicia cuando quieras.' Yellow }
$g = Gastado; if ($g -and $g.Hilo -lt 20) { Acaba 'BIEN: SysMain casi no gasta y la compresion de memoria sigue.' Green } else { Acaba 'SysMain sigue gastando.  No es solo la precarga.' Yellow }
