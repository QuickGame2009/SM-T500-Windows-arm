# La barra de tareas no va: apunta el estado, reinicia el Explorador y pregunta.  No cambia ningun ajuste ni driver
$aqui = Split-Path -Parent $MyInvocation.MyCommand.Path; $sal = "$aqui\resultado.txt"
function Di($t) { Write-Host $t; Add-Content $sal $t -Encoding UTF8 }
function Apunta($x) { ($x | Out-String -Width 300) -split "`r?`n" | Where-Object { $_.Trim() } | ForEach-Object { Add-Content $sal "  $($_ -replace '(?i)([0-9a-f]{2}[:-]){5}[0-9a-f]{2}', '(direccion)')" -Encoding UTF8 } }
Remove-Item $sal -ErrorAction SilentlyContinue
$ini = (Get-CimInstance Win32_OperatingSystem).LastBootUpTime
Di "BARRA DE TAREAS, $(Get-Date -Format 'yyyy-MM-dd HH:mm'), encendida desde $($ini.ToString('yyyy-MM-dd HH:mm'))"
$nom = 'explorer', 'StartMenuExperienceHost', 'ShellExperienceHost', 'ShellHost', 'SearchHost', 'TextInputHost', 'sihost', 'dwm'
function Procesos { Apunta (Get-Process $nom -ErrorAction SilentlyContinue | Select-Object Name, Id, Responding, @{n='CPU';e={[int]$_.CPU}}, @{n='MB';e={[int]($_.WorkingSet64/1MB)}}, @{n='Desde';e={$_.StartTime.ToString('HH:mm:ss')}} | Format-Table -AutoSize) }
Di '######## programas del escritorio, antes'; Procesos
Di '######## drivers y servicios'
Apunta (Get-PnpDevice -PresentOnly -ErrorAction SilentlyContinue | Where-Object { $_.Service -match '^(T500|Himax)' } | Select-Object Service, Status, Problem | Format-Table -AutoSize)
Apunta (Get-Service WlanSvc, StateRepository, AppXSvc, Audiosrv, Dhcp, NlaSvc, netprofm -ErrorAction SilentlyContinue | Select-Object Name, Status, StartType | Format-Table -AutoSize)
$o = Get-CimInstance Win32_OperatingSystem; Di "memoria libre: $([int]($o.FreePhysicalMemory/1024)) MB; disco libre: $([int]((Get-PSDrive C).Free/1MB)) MB"
Di '######## fallos desde que se encendio'
Apunta (Get-WinEvent -FilterHashtable @{ LogName = 'Application'; Level = 1, 2; StartTime = $ini } -MaxEvents 25 -ErrorAction SilentlyContinue | ForEach-Object { "$($_.TimeCreated.ToString('HH:mm:ss')) $($_.ProviderName) $($_.Id) $(($_.Message -replace '\s+', ' '))" })
Apunta (Get-WinEvent -FilterHashtable @{ LogName = 'System'; Level = 1, 2; StartTime = $ini } -MaxEvents 25 -ErrorAction SilentlyContinue | ForEach-Object { "$($_.TimeCreated.ToString('HH:mm:ss')) $($_.ProviderName) $($_.Id) $(($_.Message -replace '\s+', ' '))" })
foreach ($l in 'HimaxSpiTouch', 'T500Wifi') { Di "######## $l"; Apunta (Get-Content "$env:windir\$l.log" -ErrorAction SilentlyContinue | Select-Object -Last 60) }
Write-Host ''; $b = Read-Host 'Con RATON, la barra de tareas funciona?  1 = si, 2 = tampoco, 3 = no tengo raton'; Di "con raton: $b"
Write-Host 'Voy a reiniciar la barra.  La pantalla parpadeara y se cerraran las carpetas abiertas.' -ForegroundColor Yellow
Stop-Process -Name StartMenuExperienceHost, ShellExperienceHost, SearchHost -Force -ErrorAction SilentlyContinue
Stop-Process -Name explorer -Force -ErrorAction SilentlyContinue      # Windows lo vuelve a abrir solo
Start-Sleep 12
if (-not (Get-Process explorer -ErrorAction SilentlyContinue)) { Di 'Windows no lo ha vuelto a abrir: se abre a mano'; Start-Process "$env:windir\explorer.exe"; Start-Sleep 6 }
Di '######## programas del escritorio, despues'; Procesos
$b = Read-Host 'Prueba ahora la barra.  1 = ya funciona, 2 = sale pero no responde, 3 = no sale'; Di "despues: $b"
Write-Host "Listo.  Mandame $sal" -ForegroundColor Green
