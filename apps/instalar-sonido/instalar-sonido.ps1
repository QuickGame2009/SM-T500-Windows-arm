# Instala el sonido (T500Dsp: el ADSP; T500Audio: la tarjeta de sonido de Windows) y lo prueba.
$ErrorActionPreference = 'Continue'
$aqui = $PSScriptRoot; $sal = "$aqui\resultado.txt"; $par = 'HKLM:\SYSTEM\CurrentControlSet\Services\T500Dsp\Parameters'
function Di($t) { Write-Host $t; Add-Content -Path $sal -Value $t -Encoding UTF8 }
function Aparato($d) { Get-PnpDevice -PresentOnly -ErrorAction SilentlyContinue | Where-Object Service -eq $d | Select-Object -First 1 }
function Version($d) { $v = Aparato $d; if ($v) { "$((Get-PnpDeviceProperty -InstanceId $v.InstanceId -KeyName DEVPKEY_Device_DriverVersion).Data) $($v.Status) $($v.Problem)" } else { 'no esta' } }
function Fin($t, $color) {
    foreach ($f in 'T500Dsp.log', 'T500Audio.log') { Di "######## $f"; Get-Content "$env:windir\$f" -ErrorAction SilentlyContinue | Select-Object -Last 250 | ForEach-Object { Add-Content $sal "  $_" } }
    Di '######## tarjetas y salidas de sonido'; Get-PnpDevice -PresentOnly -Class MEDIA, AudioEndpoint -ErrorAction SilentlyContinue | ForEach-Object { Di "  $($_.Status) $($_.Problem) $($_.FriendlyName) [$($_.InstanceId)]" }
    Di "  servicios: $((Get-Service Audiosrv, AudioEndpointBuilder | ForEach-Object { "$($_.Name) $($_.Status)" }) -join ', ')"
    Get-WinEvent -FilterHashtable @{ LogName = 'Application'; Id = 1000; StartTime = (Get-Date).AddHours(-1) } -ErrorAction SilentlyContinue | Where-Object Message -match 'audiodg|audiosrv' | Select-Object -First 5 | ForEach-Object { Di "  $($_.TimeCreated.ToString('HH:mm:ss')) $($_.Message -replace '\s+', ' ')" }
    Compress-Archive -Force -DestinationPath "$aqui\resultado.zip" -Path $sal
    Write-Host ''; Write-Host $t -ForegroundColor $color; Write-Host 'Mandame resultado.zip.' -ForegroundColor Green; exit
}
function Reinicia($t) { Write-Host $t -ForegroundColor Yellow; Write-Host 'Guarda tus cosas.  Despues abre OTRA VEZ este archivo.' -ForegroundColor Yellow; Read-Host 'Pulsa Intro para reiniciar' | Out-Null; shutdown /r /t 3; exit }
function Volumen($n) { $w = New-Object -ComObject WScript.Shell; for ($i = 0; $i -lt 52; $i++) { $w.SendKeys([string][char]174) }; Start-Sleep -Milliseconds 300; for ($i = 0; $i -lt $n / 2; $i++) { $w.SendKeys([string][char]175) }; Start-Sleep -Milliseconds 300 }
function Wav($ruta, $notas) {   # notas: frecuencia izquierda, frecuencia derecha, segundos
    $m = New-Object IO.MemoryStream; $b = New-Object IO.BinaryWriter $m
    foreach ($n in $notas) { $t = [int](48000 * $n[2]); for ($i = 0; $i -lt $t; $i++) { $e = [Math]::Min(1, [Math]::Min($i, $t - $i) / 2400.0) * 8000
        foreach ($f in $n[0], $n[1]) { $b.Write([int16]$(if ($f) { $e * [Math]::Sin(6.283185307 * $f * $i / 48000) } else { 0 })) } } }
    $d = $m.ToArray(); $s = New-Object IO.BinaryWriter ([IO.File]::Create($ruta)); $s.Write([Text.Encoding]::ASCII.GetBytes('RIFF')); $s.Write([int](36 + $d.Length)); $s.Write([Text.Encoding]::ASCII.GetBytes('WAVEfmt ')); $s.Write(16)
    $s.Write([int16]1); $s.Write([int16]2); $s.Write(48000); $s.Write(192000); $s.Write([int16]4); $s.Write([int16]16); $s.Write([Text.Encoding]::ASCII.GetBytes('data')); $s.Write([int]$d.Length); $s.Write($d); $s.Close()
}
Set-Content $sal "SONIDO, $(Get-Date -Format 'yyyy-MM-dd HH:mm'), encendida desde $((Get-CimInstance Win32_OperatingSystem).LastBootUpTime.ToString('HH:mm'))" -Encoding UTF8

$nueva = (Get-FileHash "$aqui\T500Audio\T500Audio.sys").Hash; $puesta = (Get-ItemProperty 'HKLM:\SOFTWARE\T500' -ErrorAction SilentlyContinue).Sonido
if ($puesta -ne $nueva) {
    Di '######## INSTALAR'
    foreach ($c in Get-ChildItem "$aqui\T500Dsp\*.cer", "$aqui\T500Audio\*.cer") { certutil -f -addstore Root $c.FullName | Out-Null; certutil -f -addstore TrustedPublisher $c.FullName | Out-Null }
    $fw = "$env:windir\T500Dsp"; New-Item -ItemType Directory $fw -Force | Out-Null; Copy-Item "$aqui\firmware\*" $fw -Force
    Remove-Item "$env:windir\T500Dsp.log", "$env:windir\T500Audio.log" -Force -ErrorAction SilentlyContinue
    # el inicio rapido guarda los drivers dormidos, y el ADSP no despierta
    Set-ItemProperty 'HKLM:\SYSTEM\CurrentControlSet\Control\Session Manager\Power' HiberbootEnabled 0 -Type DWord -ErrorAction SilentlyContinue
    foreach ($d in 'T500Audio', 'T500Dsp') { & "$aqui\T500Instalar.exe" quitar "ROOT\$d" | Out-Null }
    if (Test-Path $par) { Set-ItemProperty $par Paso 0 -Type DWord; Remove-ItemProperty $par Hecho, Probar -ErrorAction SilentlyContinue }
    foreach ($d in 'T500Dsp', 'T500Audio') { & "$aqui\T500Instalar.exe" instalar "$aqui\$d\$d.inf" "ROOT\$d" | ForEach-Object { Di "  $_" }; Di "  $d $(Version $d)" }
    if (-not (Aparato T500Dsp) -or -not (Aparato T500Audio)) { Fin 'No se ha instalado bien.' Red }
    if (-not (Test-Path 'HKLM:\SOFTWARE\T500')) { New-Item 'HKLM:\SOFTWARE\T500' | Out-Null }; Set-ItemProperty 'HKLM:\SOFTWARE\T500' Sonido $nueva
}
Di "T500Dsp $(Version T500Dsp); T500Audio $(Version T500Audio)"
$paso = (Get-ItemProperty $par -ErrorAction SilentlyContinue).Paso
Write-Host 'Esperando a que arranque el ADSP...'; $t = [Diagnostics.Stopwatch]::StartNew()
while (-not ($h = (Get-ItemProperty $par -ErrorAction SilentlyContinue).Hecho) -and $t.Elapsed.TotalSeconds -lt 60) { Start-Sleep 1 }
Di "ADSP: $h a los $([int]$t.Elapsed.TotalSeconds) s"
$ultimo = (Get-Content "$env:windir\T500Dsp.log" -ErrorAction SilentlyContinue | Select-Object -Last 12) -join ' '
if ($h -ne 1) {
    if ($ultimo -match 'reiniciala') { Remove-ItemProperty $par Hecho -ErrorAction SilentlyContinue; Reinicia 'El ADSP ya se habia usado desde que encendiste la tablet: hay que reiniciar una vez.' }
    if ($ultimo -match 'se corto en el paso') { Set-ItemProperty $par Paso 0 -Type DWord }
    Fin 'El ADSP no ha quedado listo.' Red
}
for ($i = 0; $i -lt 20 -and -not (Get-PnpDevice -PresentOnly -Class AudioEndpoint -Status OK -ErrorAction SilentlyContinue); $i++) { Start-Sleep 1 }

Di '######## PROBAR'
Volumen 16
$w = "$env:TEMP\t500sonido.wav"; Wav $w @(@(523, 0, 0.8), @(0, 0, 0.3), @(0, 659, 0.8), @(0, 0, 0.3), @(523, 659, 0.4), @(659, 784, 0.4), @(784, 1047, 0.9))
Write-Host 'Va a sonar algo FLOJO, con el volumen de Windows al 16 %: izquierda, derecha y tres notas.  No acerques el oido.' -ForegroundColor Green
Read-Host 'Pulsa Intro para empezar' | Out-Null
$t.Restart(); try { (New-Object Media.SoundPlayer $w).PlaySync(); Di "reproducido en $($t.ElapsedMilliseconds) ms (lo justo serian unos 3900)" } catch { Di "NO SE REPRODUCE: $_" }
$r = Read-Host 'Lo has oido?  1 = limpio, 2 = con ruidos o cortes, 3 = no'
Di "se oye: $r"
if ($r -ne '3') {
    Di "lados: $(Read-Host 'La primera nota a la izquierda y la segunda a la derecha (tablet apaisada)?  1 = si, 2 = al reves, 3 = no lo distingo')"
    Write-Host 'Ahora prueba lo normal: un video en Edge, subiendo el volumen poco a poco.  Deja esta ventana abierta.' -ForegroundColor Green
    Di "video: $(Read-Host 'Como suena?  1 = bien, 2 = con cortes, 3 = distorsiona, 4 = no suena')"
    Di "al maximo: $(Read-Host 'Y al volumen maximo?  1 = suficiente, 2 = se queda corto, 3 = demasiado fuerte, 4 = no lo he probado')"
}
Fin 'LISTO.' Green
