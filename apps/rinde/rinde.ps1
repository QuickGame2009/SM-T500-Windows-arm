# Lo que rinde la GPU de verdad.  Primera vez: instala T500Gpu y T500Display y reinicia.  Segunda: mide a varias velocidades (unos 2 minutos) y lo deja todo como estaba.
$ErrorActionPreference = 'Continue'
$aqui = $PSScriptRoot; $sal = "$aqui\resultado.txt"; $marca = "$env:windir\T500Gpu\instalado-rinde.txt"; $reg = "$env:windir\T500Gpu.log"; $pg = 'HKLM:\SYSTEM\CurrentControlSet\Services\T500Gpu\Parameters'
function Di($t) { Write-Host $t; Add-Content -Path $sal -Value $t -Encoding UTF8 }
function Puesto($d) { $v = Get-PnpDevice -PresentOnly -ErrorAction SilentlyContinue | Where-Object Service -eq $d | Select-Object -First 1; if ($v) { "$((Get-PnpDeviceProperty -InstanceId $v.InstanceId -KeyName DEVPKEY_Device_DriverVersion).Data) $($v.Status)" } else { 'no esta' } }
$todos = 'T500Gpu', 'T500Display'
$arranque = (Get-CimInstance Win32_OperatingSystem).LastBootUpTime.ToString('yyyyMMddHHmmss'); $este = (Get-FileHash "$aqui\T500Gpu\T500Gpu.sys").Hash.Substring(0, 16)
$m = @(Get-Content $marca -ErrorAction SilentlyContinue)
if ($m.Count -ge 2 -and $m[0] -eq $este -and $m[1] -eq $arranque) { Write-Host 'Falta reiniciar.  Guarda tus cosas.' -ForegroundColor Yellow; Read-Host 'Pulsa Intro para reiniciar' | Out-Null; shutdown /r /t 3; exit }
if ($m.Count -lt 2 -or $m[0] -ne $este) {
    Remove-Item "$aqui\resultado.*" -Force -ErrorAction SilentlyContinue
    Di "RINDE, $(Get-Date -Format 'yyyy-MM-dd HH:mm'): INSTALAR"
    while (Get-Process hl2, limbo, hl, steam, MiniMetro -ErrorAction SilentlyContinue) { Write-Host 'Cierra los juegos y Steam del todo (icono junto al reloj, Salir) y pulsa Intro.' -ForegroundColor Yellow; Read-Host | Out-Null }
    $c = 'HKLM:\SYSTEM\CurrentControlSet\Control\Class\' + (Get-ItemProperty 'HKLM:\SYSTEM\CurrentControlSet\Enum\ACPI\SMTA0007\0').Driver; $par = 'HKLM:\SYSTEM\CurrentControlSet\Services\T500Display\Parameters'
    $nom = 'UserModeDriverName', 'UserModeDriverNameWow', 'InstalledDisplayDrivers', 'OpenGLDriverName', 'OpenGLVersion', 'OpenGLFlags', 'OpenGLDriverNameWow', 'OpenGLVersionWow', 'OpenGLFlagsWow'; $val = @{}
    foreach ($n in $nom) { $val[$n] = (Get-ItemProperty $c).$n }; $com = (Get-ItemProperty $par).Completa; $arr = (Get-ItemProperty $par).Arranque
    foreach ($d in $todos) {
        Di "$d $(Puesto $d)"
        foreach ($f in Get-ChildItem "$aqui\$d\*.cer") { certutil -f -addstore Root $f.FullName | Out-Null; certutil -f -addstore TrustedPublisher $f.FullName | Out-Null }
        pnputil /add-driver "$aqui\$d\$d.inf" /install | Where-Object { $_.Trim() } | ForEach-Object { Di "  $_" }
        if ($LASTEXITCODE -notin 0, 259, 3010, 1641) { Di "  FALLO $LASTEXITCODE"; Write-Host 'No se ha podido instalar.  No reinicies y mandame resultado.txt.' -ForegroundColor Red; exit }
    }
    Start-Sleep 4
    $c = 'HKLM:\SYSTEM\CurrentControlSet\Control\Class\' + (Get-ItemProperty 'HKLM:\SYSTEM\CurrentControlSet\Enum\ACPI\SMTA0007\0').Driver
    foreach ($n in $nom) { if ($null -ne $val[$n] -and $null -eq (Get-ItemProperty $c).$n) { New-ItemProperty $c $n -PropertyType $(if ($val[$n] -is [int]) { 'DWord' } else { 'MultiString' }) -Value $val[$n] -Force | Out-Null; Di "repuesto $n" } }
    if ($null -ne $com) { Set-ItemProperty $par Completa $com -Type DWord }; if ($null -ne $arr) { Set-ItemProperty $par Arranque $arr -Type DWord }
    Set-Content $marca $este, $arranque -Encoding ASCII
    Write-Host ''; Write-Host 'PUESTO.  Guarda tus cosas: hay que reiniciar.  Despues abre OTRA VEZ este archivo.' -ForegroundColor Green
    Read-Host 'Pulsa Intro para reiniciar' | Out-Null; shutdown /r /t 3; exit
}
Di "######## MEDIR, $(Get-Date -Format 'HH:mm')"; foreach ($d in $todos) { Di "$d $(Puesto $d)" }
while (Get-Process hl2, limbo, hl, steam, MiniMetro -ErrorAction SilentlyContinue) { Write-Host 'Cierra los juegos y Steam del todo y pulsa Intro.' -ForegroundColor Yellow; Read-Host | Out-Null }
$antes = @(Get-Content $reg -ErrorAction SilentlyContinue).Count
if (-not (Test-Path $pg)) { New-Item $pg -Force | Out-Null }
function Pon($n, $v) { Set-ItemProperty $pg $n $v -Type DWord }
try {
    foreach ($k in @(4, 0, '900 MHz'), @(3, 0, '745 MHz'), @(1, 0, '465 MHz'), @(4, 1, '900 MHz, relojes siempre andando')) {
        Write-Host "Midiendo a $($k[2]).  No toques nada..." -ForegroundColor Cyan
        Pon MideVel $k[0]; Pon MideReposo $k[1]; Pon MideGpu 1
        $p = Start-Process "$aqui\T500Mide9-x86.exe" '/carga 5' -WorkingDirectory $aqui -PassThru -NoNewWindow -RedirectStandardOutput "$aqui\s.txt" -RedirectStandardError "$aqui\e.txt"; $null = $p.Handle
        $bien = $p.WaitForExit(60000); if (-not $bien) { $p.Kill() }; Start-Sleep 1
        Di "==== $($k[2]), $(if ($bien) { "salida $($p.ExitCode)" } else { 'NO ACABA' })"; Get-Content "$aqui\s.txt" | ForEach-Object { Di $_ }
    }
} finally { Pon MideGpu 0; Pon MideReposo 0; Start-Sleep 2; Remove-Item "$aqui\s.txt", "$aqui\e.txt" -Force -ErrorAction SilentlyContinue }
Di '######## T500Gpu.log'
Get-Content $reg -ErrorAction SilentlyContinue | Select-Object -Skip $antes | Select-Object -Last 400 | Add-Content $sal -Encoding UTF8
Write-Host ''; Write-Host 'LISTO, todo como estaba.  Mandame resultado.txt.' -ForegroundColor Green
