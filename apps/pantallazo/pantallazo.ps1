# Recoge lo que Windows haya apuntado del ultimo pantallazo azul.  No instala ni cambia nada.
$ErrorActionPreference = 'Continue'
$aqui = $PSScriptRoot; $sal = "$aqui\resultado.txt"; $tmp = "$env:TEMP\t500pantallazo"
function Di($x) { Write-Host $x; Add-Content $sal $x -Encoding UTF8 }
Remove-Item "$aqui\resultado.*", $tmp -Recurse -Force -ErrorAction SilentlyContinue; New-Item -ItemType Directory $tmp | Out-Null
Set-Content $sal "PANTALLAZO, $(Get-Date -Format 'yyyy-MM-dd HH:mm'), encendida desde $((Get-CimInstance Win32_OperatingSystem).LastBootUpTime.ToString('HH:mm:ss'))" -Encoding UTF8
$k = Get-ItemProperty 'HKLM:\SYSTEM\CurrentControlSet\Control\CrashControl'
Di "  volcado: tipo $($k.CrashDumpEnabled), $($k.DumpFile), $($k.MinidumpDir)"
Get-CimInstance Win32_PageFileUsage | ForEach-Object { Di "  paginacion: $($_.Name), $($_.AllocatedBaseSize) MB" }
Di '######## codigos'
Get-WinEvent -FilterHashtable @{ LogName = 'System'; StartTime = (Get-Date).AddDays(-2) } -ErrorAction SilentlyContinue | Where-Object { ($_.ProviderName -match 'WER-SystemErrorReporting|BugCheck' -and $_.Id -eq 1001) -or ($_.ProviderName -match 'Kernel-Power' -and $_.Id -eq 41) -or $_.Id -in 6008, 1074, 161, 46, 49 } | Select-Object -First 30 | ForEach-Object {
  Di "  $($_.TimeCreated.ToString('dd HH:mm:ss')) $($_.ProviderName) $($_.Id): $(($_.Message -replace '\s+', ' '))"
  if ($_.Id -eq 41) { Di "      $((([xml]$_.ToXml()).Event.EventData.Data | Where-Object Name -match 'Bugcheck' | ForEach-Object { '{0}={1}' -f $_.Name, $_.'#text' }) -join ' ')" }
}
Di '######## volcados'
$v = @(Get-ChildItem "$env:windir\Minidump\*.dmp", "$env:windir\MEMORY.DMP", "$env:windir\LiveKernelReports\*.dmp", "$env:windir\LiveKernelReports\*\*.dmp" -ErrorAction SilentlyContinue | Sort-Object LastWriteTime -Descending)
$v | Select-Object -First 15 | ForEach-Object { Di "  $($_.LastWriteTime.ToString('dd HH:mm:ss')) $($_.FullName), $([int]($_.Length / 1KB)) KB" }
$v | Where-Object { $_.Length -lt 20MB -and $_.LastWriteTime -gt (Get-Date).AddDays(-1) } | Select-Object -First 4 | ForEach-Object { Copy-Item $_.FullName $tmp }
$g = $v | Where-Object Name -eq 'MEMORY.DMP' | Select-Object -First 1        # del grande, solo la cabecera: codigo, parametros y registros
if ($g) { $f = [IO.File]::Open($g.FullName, 'Open', 'Read', 'ReadWrite'); $b = New-Object byte[] 65536; [void]$f.Read($b, 0, 65536); $f.Close(); [IO.File]::WriteAllBytes("$tmp\MEMORY-cabecera.bin", $b) }
Di '######## sucesos alrededor'
$q = Get-WinEvent -FilterHashtable @{ LogName = 'System'; ProviderName = 'Microsoft-Windows-Kernel-Power'; Id = 41 } -MaxEvents 1 -ErrorAction SilentlyContinue
$h = if ($q) { $q.TimeCreated } else { Get-Date }
Get-WinEvent -FilterHashtable @{ LogName = 'System'; StartTime = $h.AddMinutes(-6); EndTime = $h.AddMinutes(2) } -ErrorAction SilentlyContinue | Select-Object -First 120 | ForEach-Object { $m = "$($_.Message)" -replace '\s+', ' '; Add-Content $sal "  $($_.TimeCreated.ToString('HH:mm:ss')) $($_.ProviderName) $($_.Id) $($m.Substring(0, [Math]::Min(220, $m.Length)))" -Encoding UTF8 }
foreach ($l in 'T500Gpu', 'T500Display', 'T500Wifi', 'T500Audio', 'T500Bt', 'HimaxSpiTouch', 'T500Plataforma', 'T500Pmic', 'T500Venus', 'T500Completa') { $p = "$env:windir\$l.log"; if (Test-Path $p) { Get-Content $p -Tail 600 -ErrorAction SilentlyContinue | Where-Object { $_ -notmatch '([0-9A-Fa-f]{2}[:-]){5}[0-9A-Fa-f]{2}' } | Set-Content "$tmp\$l.txt" -Encoding UTF8 } }
Di '######## antes de cada corte, por orden de apunte (la hora de la tablet salta al encender)'
Get-WinEvent -FilterHashtable @{ LogName = 'System'; ProviderName = 'Microsoft-Windows-Kernel-Power'; Id = 41 } -MaxEvents 3 -ErrorAction SilentlyContinue | ForEach-Object {
  $f = $_.RecordId; Di "  -- corte en el apunte $f"
  Get-WinEvent -LogName System -FilterXPath "*[System[EventRecordID>=$($f - 90) and EventRecordID<=$f]]" -ErrorAction SilentlyContinue | Where-Object ProviderName -notmatch 'HttpService|FilterManager|WLAN|Processor-Power' | ForEach-Object { $m = "$($_.Message)" -replace '\s+', ' '; Add-Content $sal "  $($_.RecordId) $($_.TimeCreated.ToString('dd HH:mm:ss')) $($_.ProviderName) $($_.Id) $($m.Substring(0, [Math]::Min(180, $m.Length)))" -Encoding UTF8 }
}
Di '######## servicios de Windows que se han cerrado solos (4 dias)'
Get-WinEvent -FilterHashtable @{ LogName = 'Application'; StartTime = (Get-Date).AddDays(-4); Id = 1000, 1001, 1002, 908, 327, 326, 508, 509, 510, 533, 455, 490 } -ErrorAction SilentlyContinue | Where-Object { $_.ProviderName -match 'ESENT' -or $_.Message -match 'svchost' } | Select-Object -First 60 | ForEach-Object { $m = "$($_.Message)" -replace '\s+', ' '; Di "  $($_.TimeCreated.ToString('dd HH:mm:ss')) $($_.ProviderName) $($_.Id) $($m.Substring(0, [Math]::Min(420, $m.Length)))" }
$w = Get-ItemProperty 'HKLM:\SYSTEM\CurrentControlSet\Control'; Di "  espera a los servicios al apagar: $($w.WaitToKillServiceTimeout) ms, separar svchost desde $($w.SvcHostSplitThresholdInKB) KB"
$e = Get-CimInstance Win32_Service -Filter "State='Running'" | Where-Object PathName -match 'svchost'
foreach ($g in $e | Group-Object ProcessId) { Add-Content $sal "  $($g.Name) $(($g.Group[0].PathName -replace '^.*svchost.exe\s*', '')): $($g.Group.Name -join ' ')" -Encoding UTF8 }
Get-Process svchost | ForEach-Object { if ($_.Modules.ModuleName -contains 'ESENT.dll') { Di "  usa ESENT.dll: $($_.Id)" } }
Di '######## versiones'
Get-PnpDevice -PresentOnly -ErrorAction SilentlyContinue | Where-Object Service -match '^(T500|Himax)' | ForEach-Object { Di "  $($_.Service) $((Get-PnpDeviceProperty -InstanceId $_.InstanceId -KeyName DEVPKEY_Device_DriverVersion).Data) $($_.Status) $($_.Problem)" }
Copy-Item $sal $tmp; Compress-Archive -Force -DestinationPath "$aqui\resultado.zip" -Path "$tmp\*"; Remove-Item $tmp -Recurse -Force
Write-Host "LISTO.  Mandame resultado.zip (en $aqui)." -ForegroundColor Green
