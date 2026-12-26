# Arranca el ADSP (sonido y sensores) una vez, mira si contesta y lo quita.  No suena nada.  De paso recoge los registros de los juegos que se bloquean.
$ErrorActionPreference = 'Continue'
$aqui = $PSScriptRoot; $sal = "$aqui\resultado.txt"; $par = 'HKLM:\SYSTEM\CurrentControlSet\Services\T500Dsp\Parameters'; $log = "$env:windir\T500Dsp.log"
function Di($t) { Write-Host $t; Add-Content -Path $sal -Value $t -Encoding UTF8 }
function Version($d) { $v = Get-PnpDevice -PresentOnly -ErrorAction SilentlyContinue | Where-Object Service -eq $d | Select-Object -First 1; if ($v) { "$((Get-PnpDeviceProperty -InstanceId $v.InstanceId -KeyName DEVPKEY_Device_DriverVersion).Data) $($v.Status)" } else { 'no esta' } }
function Fin($t, $color) {
    Di '######## registro del ADSP'; Get-Content $log -ErrorAction SilentlyContinue | ForEach-Object { Add-Content $sal "  $_" }
    Di '######## registro del RPM'; Get-Content "$env:windir\T500Rpm.log" -ErrorAction SilentlyContinue | Select-Object -Last 40 | ForEach-Object { Add-Content $sal "  $_" }
    Compress-Archive -Force -DestinationPath "$aqui\resultado.zip" -Path @(Get-ChildItem "$aqui\resultado.txt", "$aqui\juego-*" -ErrorAction SilentlyContinue | ForEach-Object FullName)
    Write-Host ''; Write-Host $t -ForegroundColor $color; Write-Host 'Mandame resultado.zip.' -ForegroundColor Green; exit
}
$paso = (Get-ItemProperty $par -ErrorAction SilentlyContinue).Paso
if ($paso) { Di "######## $(Get-Date -Format 'HH:mm'): la vez anterior se corto en el paso $paso"; Set-ItemProperty $par Paso 0; Fin "La prueba anterior se corto en el paso $paso.  No la repito." Yellow }

Remove-Item "$aqui\resultado.*", "$aqui\juego-*" -Force -ErrorAction SilentlyContinue
Di "ADSP, $(Get-Date -Format 'yyyy-MM-dd HH:mm'), encendida desde $((Get-CimInstance Win32_OperatingSystem).LastBootUpTime.ToString('HH:mm'))"
Di '######## juegos bloqueados (hoy)'
$n = 0
Get-ChildItem 'C:\Users\*\AppData\LocalLow\*\*\Player*.log' -ErrorAction SilentlyContinue | Where-Object LastWriteTime -gt (Get-Date).Date | ForEach-Object { $n++; Copy-Item $_.FullName "$aqui\juego-$n-$($_.Name)"; Di "  $($_.FullName), $($_.LastWriteTime.ToString('HH:mm:ss')), $($_.Length) bytes" }
Get-WinEvent -FilterHashtable @{ LogName = 'Application'; Id = 1000, 1001, 1002; StartTime = (Get-Date).Date } -ErrorAction SilentlyContinue | Select-Object -First 15 | ForEach-Object { Di "  $($_.TimeCreated.ToString('HH:mm:ss')) $($_.Id) $(($_.Message -replace '\s+', ' ').Substring(0, [Math]::Min(500, ($_.Message -replace '\s+', ' ').Length)))" }
Get-WinEvent -FilterHashtable @{ LogName = 'System'; Level = 1, 2, 3; StartTime = (Get-Date).Date } -ErrorAction SilentlyContinue | Where-Object { $_.ProviderName -match 'isplay|dxg|Kernel-Power|BugCheck|WER' } | Select-Object -First 15 | ForEach-Object { Di "  $($_.TimeCreated.ToString('HH:mm:ss')) $($_.ProviderName) $($_.Id) $(($_.Message -split "`n")[0])" }
foreach ($f in 'T500Gpu.log', 'T500Completa.log', 'T500Display.log') { Get-Content "$env:windir\$f" -ErrorAction SilentlyContinue | Select-Object -Last 400 | Set-Content "$aqui\juego-$f" }

Di "######## INSTALAR: T500Rpm $(Version T500Rpm)"
foreach ($c in Get-ChildItem "$aqui\T500Rpm\*.cer", "$aqui\T500Dsp\*.cer") { certutil -f -addstore Root $c.FullName | Out-Null; certutil -f -addstore TrustedPublisher $c.FullName | Out-Null }
pnputil /add-driver "$aqui\T500Rpm\T500Rpm.inf" /install | Where-Object { $_.Trim() } | ForEach-Object { Di "  $_" }; $r = $LASTEXITCODE
Di "  T500Rpm $(Version T500Rpm) (salida $r)"
if ($r -in 3010, 1641) { Write-Host 'Windows pide reiniciar.  Reinicia y abre OTRA VEZ este archivo.' -ForegroundColor Yellow; Read-Host 'Pulsa Intro para reiniciar'; shutdown /r /t 3; exit }
if ($r -notin 0, 259) { Fin 'T500Rpm no se ha instalado.' Red }
$fw = "$env:windir\T500Dsp"; New-Item -ItemType Directory $fw -Force | Out-Null; Copy-Item "$aqui\firmware\adsp.*" $fw -Force
Di "  firmware: $((Get-ChildItem "$fw\adsp.*").Count) archivos"
Remove-Item $log -Force -ErrorAction SilentlyContinue
& "$aqui\T500Instalar.exe" quitar ROOT\T500Dsp | Out-Null
& "$aqui\T500Instalar.exe" instalar "$aqui\T500Dsp\T500Dsp.inf" ROOT\T500Dsp | ForEach-Object { Di "  $_" }
$id = (Get-PnpDevice -PresentOnly | Where-Object Service -eq 'T500Dsp' | Select-Object -First 1).InstanceId
if (-not $id -or -not (Test-Path $par)) { Fin 'T500Dsp no se ha instalado.' Red }

Di '######## PROBAR'
Write-Host 'Arrancando el ADSP.  Puede tardar un minuto.  Si la tablet se reinicia sola, abre otra vez este archivo.' -ForegroundColor Yellow
Remove-ItemProperty $par Hecho -ErrorAction SilentlyContinue; Set-ItemProperty $par Probar 1 -Type DWord
Disable-PnpDevice -InstanceId $id -Confirm:$false; Enable-PnpDevice -InstanceId $id -Confirm:$false
$t = [Diagnostics.Stopwatch]::StartNew(); while (-not ($h = (Get-ItemProperty $par).Hecho) -and $t.Elapsed.TotalSeconds -lt 90) { Start-Sleep 1 }
Di "resultado $h a los $([int]$t.Elapsed.TotalSeconds) s"
Start-Sleep 20      # que siga vivo un rato
Di "a los 20 s: $(Version T500Dsp); Bluetooth y demas: T500Rpm $(Version T500Rpm), T500Bt $(Version T500Bt), T500Sd $(Version T500Sd)"
& "$aqui\T500Instalar.exe" quitar ROOT\T500Dsp | ForEach-Object { Di "  $_" }
if ($h -eq 1) { Fin 'EL ADSP FUNCIONA y contesta a Windows.' Green } else { Fin 'No ha llegado al final; el registro dice hasta donde.' Yellow }
