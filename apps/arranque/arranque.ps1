# Recoge lo que dejan los encendidos, para buscar el cuelgue en la animacion de carga.  Deja puesto el registro de arranque de Windows (ntbtlog.txt).
$ErrorActionPreference = 'Continue'; $t = "$PSScriptRoot\t"; $zip = "$PSScriptRoot\arranque.zip"
Remove-Item $t, $zip -Recurse -Force -ErrorAction SilentlyContinue; New-Item -ItemType Directory $t -Force | Out-Null
Write-Host 'Recogiendo registros...'
Get-WinEvent -FilterHashtable @{ LogName = 'System'; StartTime = (Get-Date).AddDays(-5) } -ErrorAction SilentlyContinue | Where-Object { $_.ProviderName -match 'Kernel-(Power|Boot|General|PnP)|EventLog|BugCheck|WER|volmgr|Ntfs|disk|stor|T500|Service Control|User32|Winlogon|Wininit|Time-Service' -and ($_.Level -le 3 -or $_.ProviderName -notmatch 'Service Control') } | Sort-Object RecordId | ForEach-Object { "$($_.RecordId) $($_.TimeCreated.ToString('dd HH:mm:ss')) $($_.ProviderName) $($_.Id) $(($_.Message -replace '\s+', ' '))" } | Set-Content "$t\sistema.txt" -Encoding UTF8
# los cortes, con todos sus datos: dicen hasta donde llego el arranque anterior
Get-WinEvent -FilterHashtable @{ LogName = 'System'; ProviderName = 'Microsoft-Windows-Kernel-Power'; Id = 41 } -MaxEvents 15 -ErrorAction SilentlyContinue | ForEach-Object { $_.ToXml() } | Set-Content "$t\cortes.txt" -Encoding UTF8
Get-WinEvent -FilterHashtable @{ LogName = 'Microsoft-Windows-Diagnostics-Performance/Operational'; Id = 100, 101, 102, 103 } -MaxEvents 30 -ErrorAction SilentlyContinue | ForEach-Object { "$($_.TimeCreated.ToString('dd HH:mm:ss')) $($_.Id) $(($_.Message -replace '\s+', ' '))" } | Set-Content "$t\tiempos.txt" -Encoding UTF8
Copy-Item "$env:windir\ntbtlog.txt", "$env:windir\T500*.log", "$env:windir\HimaxSpiTouch.log" $t -ErrorAction SilentlyContinue
Get-ChildItem 'HKLM:\SYSTEM\CurrentControlSet\Services' -ErrorAction SilentlyContinue | Where-Object PSChildName -match '^(T500|Himax)' | ForEach-Object { "## $($_.PSChildName) inicio $((Get-ItemProperty $_.PSPath).Start)"; Get-ItemProperty "$($_.PSPath)\Parameters" -ErrorAction SilentlyContinue | Select-Object * -ExcludeProperty PS*, Mac* | Out-String } | Set-Content "$t\drivers.txt" -Encoding UTF8
bcdedit /enum | Out-File "$t\bcd.txt" -Encoding utf8; powercfg /a | Out-File "$t\energia.txt" -Encoding utf8
"HiberbootEnabled $((Get-ItemProperty 'HKLM:\SYSTEM\CurrentControlSet\Control\Session Manager\Power' -ErrorAction SilentlyContinue).HiberbootEnabled)" | Add-Content "$t\energia.txt"
if (-not $env:T500_PRUEBA) { Read-Host 'Cuando se colgo por ultima vez? (dia y hora, mas o menos)' | Set-Content "$t\cuando.txt" -Encoding UTF8 }
Compress-Archive "$t\*" $zip -Force; Remove-Item $t -Recurse -Force
Write-Host 'LISTO.  Mandame arranque.zip, de esta misma carpeta.' -ForegroundColor Green
