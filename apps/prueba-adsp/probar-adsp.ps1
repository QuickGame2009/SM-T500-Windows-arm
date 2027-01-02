# Primer doble clic: pone las DLL de Direct3D y OpenGL, prueba los altavoces (cuatro pitidos flojos y uno con todos) y reinicia.
# Segundo doble clic, despues de jugar: recoge los registros.
$ErrorActionPreference = 'Continue'
$aqui = $PSScriptRoot; $sal = "$aqui\resultado.txt"; $par = 'HKLM:\SYSTEM\CurrentControlSet\Services\T500Dsp\Parameters'; $log = "$env:windir\T500Dsp.log"
function Di($t) { Write-Host $t; Add-Content -Path $sal -Value $t -Encoding UTF8 }
function Version($d) { $v = Get-PnpDevice -PresentOnly -ErrorAction SilentlyContinue | Where-Object Service -eq $d | Select-Object -First 1; if ($v) { "$((Get-PnpDeviceProperty -InstanceId $v.InstanceId -KeyName DEVPKEY_Device_DriverVersion).Data) $($v.Status)" } else { 'no esta' } }
$marca = "$env:windir\T500Gpu\instalado-adsp3.txt"; $arranque = (Get-CimInstance Win32_OperatingSystem).LastBootUpTime
function Juegos {
    Di '######## juegos (hoy)'
    Remove-Item "$aqui\juego-*" -Force -ErrorAction SilentlyContinue; $n = 0
    Get-ChildItem 'C:\Users\*\AppData\LocalLow\*\*\Player*.log' -ErrorAction SilentlyContinue | Where-Object LastWriteTime -gt (Get-Date).Date | ForEach-Object { $n++; Copy-Item $_.FullName "$aqui\juego-$n-$($_.Name)"; Di "  $($_.FullName), $($_.LastWriteTime.ToString('HH:mm:ss')), $($_.Length) bytes" }
    Get-WinEvent -FilterHashtable @{ LogName = 'Application'; Id = 1000, 1002; StartTime = $arranque } -ErrorAction SilentlyContinue | Select-Object -First 20 | ForEach-Object { $m = $_.Message -replace '\s+', ' '; Di "  $($_.TimeCreated.ToString('HH:mm:ss')) $($_.Id) $($m.Substring(0, [Math]::Min(500, $m.Length)))" }
    foreach ($f in 'T500Gpu.log', 'T500Completa.log', 'T500Display.log') { Get-Content "$env:windir\$f" -ErrorAction SilentlyContinue | Select-Object -Last 900 | Set-Content "$aqui\juego-$f" }
}
function Fin($t, $color) {
    Di '######## registro del ADSP'; Get-Content $log -ErrorAction SilentlyContinue | ForEach-Object { Add-Content $sal "  $_" }
    Di '######## registro del RPM'; Get-Content "$env:windir\T500Rpm.log" -ErrorAction SilentlyContinue | Select-Object -Last 40 | ForEach-Object { Add-Content $sal "  $_" }
    Compress-Archive -Force -DestinationPath "$aqui\resultado.zip" -Path @(Get-ChildItem "$aqui\resultado.txt", "$aqui\juego-*" -ErrorAction SilentlyContinue | ForEach-Object FullName)
    Write-Host ''; Write-Host $t -ForegroundColor $color; Write-Host 'Mandame resultado.zip.' -ForegroundColor Green; exit
}
$paso = (Get-ItemProperty $par -ErrorAction SilentlyContinue).Paso
if ($paso) { Di "######## $(Get-Date -Format 'HH:mm'): la vez anterior se corto en el paso $paso"; Set-ItemProperty $par Paso 0; Fin "La prueba anterior se corto en el paso $paso.  No la repito." Yellow }

if ((Get-Content $marca -ErrorAction SilentlyContinue) -and (Get-Content $marca) -ne $arranque.ToString('yyyyMMddHHmmss')) {
    if ((Read-Host 'Has jugado ya a Mini Metro?  1 = si, recoger los registros; 2 = no, todavia no') -ne '1') { exit }
    Di "######## DESPUES, $(Get-Date -Format 'HH:mm'), encendida desde $($arranque.ToString('HH:mm'))"
    Di "Mini Metro: $(Read-Host 'Como va?  1 = bien, 2 = a golpes, 3 = se cierra, 4 = se ve mal')"
    Juegos; Remove-Item $marca; Fin 'LISTO.' Green
}
if (Test-Path 'HKLM:\SYSTEM\CurrentControlSet\Services\T500Dsp\Sesion') {
    Write-Host 'El ADSP ya se ha usado desde que encendiste la tablet, y solo se puede arrancar una vez.  Guarda tus cosas; despues de reiniciar abre OTRA VEZ este archivo.' -ForegroundColor Yellow
    Read-Host 'Pulsa Intro para reiniciar' | Out-Null; shutdown /r /t 3; exit
}
Remove-Item "$aqui\resultado.*" -Force -ErrorAction SilentlyContinue
Di "ADSP, $(Get-Date -Format 'yyyy-MM-dd HH:mm'), encendida desde $($arranque.ToString('HH:mm'))"
Di '######## DLL de Direct3D y OpenGL'
while (Get-Process hl, steam, MiniMetro -ErrorAction SilentlyContinue) { Write-Host 'Cierra los juegos y Steam del todo (icono junto al reloj, Salir) y pulsa Intro.' -ForegroundColor Yellow; Read-Host | Out-Null }
foreach ($f in Get-ChildItem "$aqui\System32\*.dll", "$aqui\SysWOW64\*.dll") {
    $dll = "$env:windir\$($f.Directory.Name)\$($f.Name)"
    Copy-Item $f.FullName "$dll.nuevo" -Force -ErrorAction SilentlyContinue
    if ((Get-FileHash "$dll.nuevo" -ErrorAction SilentlyContinue).Hash -ne (Get-FileHash $f.FullName).Hash) { Di "$($f.Name): NO SE HA COPIADO: $($Error[0])"; Fin 'No reinicies.' Red }
    Remove-Item "$dll.viejo*" -ErrorAction SilentlyContinue; $v = "$dll.viejo$(Get-Random)"
    if (Test-Path $dll) { Move-Item $dll $v -ErrorAction SilentlyContinue }
    Move-Item "$dll.nuevo" $dll -Force -ErrorAction SilentlyContinue
    if (-not (Test-Path $dll)) { Move-Item $v $dll }
    icacls $dll /grant '*S-1-15-2-1:(RX)' '*S-1-15-2-2:(RX)' /q | Out-Null
    Di "$($f.Directory.Name)\$($f.Name): $(if ((Get-FileHash $dll).Hash -eq (Get-FileHash $f.FullName).Hash) { 'puesta' } else { 'SE QUEDA LA DE ANTES' })"
}
Set-Content $marca $arranque.ToString('yyyyMMddHHmmss') -Encoding ASCII

Di "######## INSTALAR: T500Rpm $(Version T500Rpm)"
foreach ($c in Get-ChildItem "$aqui\T500Rpm\*.cer", "$aqui\T500Dsp\*.cer") { certutil -f -addstore Root $c.FullName | Out-Null; certutil -f -addstore TrustedPublisher $c.FullName | Out-Null }
pnputil /add-driver "$aqui\T500Rpm\T500Rpm.inf" /install | Where-Object { $_.Trim() } | ForEach-Object { Di "  $_" }; $r = $LASTEXITCODE
Di "  T500Rpm $(Version T500Rpm) (salida $r)"
if ($r -in 3010, 1641) { Write-Host 'Windows pide reiniciar.  Reinicia y abre OTRA VEZ este archivo.' -ForegroundColor Yellow; Read-Host 'Pulsa Intro para reiniciar'; shutdown /r /t 3; exit }
if ($r -notin 0, 259) { Fin 'T500Rpm no se ha instalado.' Red }
$fw = "$env:windir\T500Dsp"; New-Item -ItemType Directory $fw -Force | Out-Null; Copy-Item "$aqui\firmware\*" $fw -Force
Di "  firmware: $((Get-ChildItem "$fw\adsp.*").Count) archivos"
Remove-Item $log -Force -ErrorAction SilentlyContinue
& "$aqui\T500Instalar.exe" quitar ROOT\T500Dsp | Out-Null
& "$aqui\T500Instalar.exe" instalar "$aqui\T500Dsp\T500Dsp.inf" ROOT\T500Dsp | ForEach-Object { Di "  $_" }
$id = (Get-PnpDevice -PresentOnly | Where-Object Service -eq 'T500Dsp' | Select-Object -First 1).InstanceId
if (-not $id -or -not (Test-Path $par)) { Fin 'T500Dsp no se ha instalado.' Red }

Di '######## PROBAR'
Write-Host 'AHORA PUEDE SONAR: cuatro pitidos muy flojos, uno en cada altavoz, y luego uno con los cuatro.  Acerca el oido.' -ForegroundColor Green
Write-Host 'Si oyes un ruido fuerte o raro, manten pulsado el boton de encendido hasta que se apague.' -ForegroundColor Yellow
Write-Host 'Si la tablet se reinicia sola, abre otra vez este archivo.' -ForegroundColor Yellow
Read-Host 'Pulsa Intro para empezar' | Out-Null
Remove-ItemProperty $par Hecho -ErrorAction SilentlyContinue; Set-ItemProperty $par Probar 1 -Type DWord
Disable-PnpDevice -InstanceId $id -Confirm:$false; Enable-PnpDevice -InstanceId $id -Confirm:$false
$t = [Diagnostics.Stopwatch]::StartNew(); while (-not ($h = (Get-ItemProperty $par).Hecho) -and $t.Elapsed.TotalSeconds -lt 90) { Start-Sleep 1 }
Di "resultado $h a los $([int]$t.Elapsed.TotalSeconds) s"
Start-Sleep 5
Di "despues: $(Version T500Dsp); Bluetooth y demas: T500Rpm $(Version T500Rpm), T500Bt $(Version T500Bt), T500Sd $(Version T500Sd)"
& "$aqui\T500Instalar.exe" quitar ROOT\T500Dsp | ForEach-Object { Di "  $_" }
Di $(if ($h -eq 1) { 'LOS CUATRO ALTAVOCES SE HAN ENCENDIDO' } else { 'No ha llegado al final; el registro dice hasta donde' })
if (Select-String -Path $log -Pattern 'PITIDO' -Quiet) {
    Di "pitidos oidos: $(Read-Host 'Cuantos de los 4 primeros pitidos has oido?  (0 a 4)')"
    Di "el ultimo: $(Read-Host 'Y el ultimo, con todos juntos?  1 = limpio, 2 = con ruido, 3 = no lo he oido')"
} else { Write-Host 'Esta vez no ha llegado a los altavoces: es normal que no hayas oido nada.' -ForegroundColor Yellow }

Write-Host ''; Write-Host 'PUESTO.  Guarda lo que tengas abierto: ahora hay que reiniciar.' -ForegroundColor Green
Write-Host 'Despues juega un rato a Mini Metro y abre OTRA VEZ este archivo.' -ForegroundColor Green
Read-Host 'Pulsa Intro para reiniciar' | Out-Null
shutdown /r /t 3
