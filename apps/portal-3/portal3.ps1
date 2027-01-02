# Portal en negro al cambiar de resolucion.  Primera vez: instala T500Display y reinicia.  Segunda: apunta que pasa y cuanta CPU gasta cada hilo mientras se juega.
$ErrorActionPreference = 'Continue'
$aqui = $PSScriptRoot; $sal = "$aqui\resultado.txt"; $marca = "$env:windir\T500Gpu\instalado-portal3.txt"; $reg = "$env:windir\T500Completa.log"
function Di($t) { Write-Host $t; Add-Content -Path $sal -Value $t -Encoding UTF8 }
function Lineas($f) { try { $s = New-Object IO.FileStream $f, 'Open', 'Read', 'ReadWrite, Delete'; $r = New-Object IO.StreamReader $s; $l = $r.ReadToEnd() -split "`r?`n"; $r.Close(); $l } catch { "NO SE PUEDE LEER $f`: $_" } }
function Puesto($d) { $v = Get-PnpDevice -PresentOnly -ErrorAction SilentlyContinue | Where-Object Service -eq $d | Select-Object -First 1; if ($v) { "$((Get-PnpDeviceProperty -InstanceId $v.InstanceId -KeyName DEVPKEY_Device_DriverVersion).Data) $($v.Status)" } else { 'no esta' } }
function Cierra { while (Get-Process hl2, limbo, hl, steam, MiniMetro -ErrorAction SilentlyContinue) { Write-Host 'Cierra los juegos y Steam del todo (icono junto al reloj, Salir) y pulsa Intro.' -ForegroundColor Yellow; Read-Host | Out-Null } }
$d = 'T500Display'
$arranque = (Get-CimInstance Win32_OperatingSystem).LastBootUpTime.ToString('yyyyMMddHHmmss'); $este = (Get-FileHash "$aqui\$d\$d.sys").Hash.Substring(0, 16)
$m = @(Get-Content $marca -ErrorAction SilentlyContinue)
if ($m.Count -ge 2 -and $m[0] -eq $este -and $m[1] -eq $arranque) { Write-Host 'Falta reiniciar.  Guarda tus cosas.' -ForegroundColor Yellow; Read-Host 'Pulsa Intro para reiniciar' | Out-Null; shutdown /r /t 3; exit }
if ($m.Count -lt 2 -or $m[0] -ne $este) {
    Remove-Item "$aqui\resultado.*" -Force -ErrorAction SilentlyContinue
    Di "PORTAL-3, $(Get-Date -Format 'yyyy-MM-dd HH:mm'): INSTALAR"
    Cierra
    $c = 'HKLM:\SYSTEM\CurrentControlSet\Control\Class\' + (Get-ItemProperty 'HKLM:\SYSTEM\CurrentControlSet\Enum\ACPI\SMTA0007\0').Driver; $par = 'HKLM:\SYSTEM\CurrentControlSet\Services\T500Display\Parameters'
    $nom = 'UserModeDriverName', 'UserModeDriverNameWow', 'InstalledDisplayDrivers', 'OpenGLDriverName', 'OpenGLVersion', 'OpenGLFlags', 'OpenGLDriverNameWow', 'OpenGLVersionWow', 'OpenGLFlagsWow'; $val = @{}
    foreach ($n in $nom) { $val[$n] = (Get-ItemProperty $c).$n }; $com = (Get-ItemProperty $par).Completa; $arr = (Get-ItemProperty $par).Arranque
    Di "$d $(Puesto $d)"
    foreach ($f in Get-ChildItem "$aqui\$d\*.cer") { certutil -f -addstore Root $f.FullName | Out-Null; certutil -f -addstore TrustedPublisher $f.FullName | Out-Null }
    pnputil /add-driver "$aqui\$d\$d.inf" /install | Where-Object { $_.Trim() } | ForEach-Object { Di "  $_" }
    if ($LASTEXITCODE -notin 0, 259, 3010, 1641) { Di "  FALLO $LASTEXITCODE"; Write-Host 'No se ha podido instalar.  No reinicies y mandame resultado.txt.' -ForegroundColor Red; exit }
    Start-Sleep 4
    $c = 'HKLM:\SYSTEM\CurrentControlSet\Control\Class\' + (Get-ItemProperty 'HKLM:\SYSTEM\CurrentControlSet\Enum\ACPI\SMTA0007\0').Driver
    foreach ($n in $nom) { if ($null -ne $val[$n] -and $null -eq (Get-ItemProperty $c).$n) { New-ItemProperty $c $n -PropertyType $(if ($val[$n] -is [int]) { 'DWord' } else { 'MultiString' }) -Value $val[$n] -Force | Out-Null; Di "repuesto $n" } }
    if ($null -ne $com) { Set-ItemProperty $par Completa $com -Type DWord }; if ($null -ne $arr) { Set-ItemProperty $par Arranque $arr -Type DWord }
    Set-Content $marca $este, $arranque -Encoding ASCII
    Write-Host ''; Write-Host 'PUESTO.  Guarda tus cosas: hay que reiniciar.  Despues abre OTRA VEZ este archivo.' -ForegroundColor Green
    Read-Host 'Pulsa Intro para reiniciar' | Out-Null; shutdown /r /t 3; exit
}
Di "######## JUGAR, $(Get-Date -Format 'HH:mm'): $d $(Puesto $d)"
while (Get-Process hl2 -ErrorAction SilentlyContinue) { Write-Host 'Cierra Portal y pulsa Intro.' -ForegroundColor Yellow; Read-Host | Out-Null }
$antes = @(Lineas $reg).Count
Write-Host 'Abre Portal desde Steam SIN parametros de lanzamiento.  Entra en una partida, juega 2 minutos y cierralo.  Deja esta ventana abierta.' -ForegroundColor Green
$t0 = Get-Date; while (-not ($p = Get-Process hl2 -ErrorAction SilentlyContinue | Select-Object -First 1)) { Start-Sleep 1; if (((Get-Date) - $t0).TotalMinutes -gt 20) { Di 'Portal no se ha abierto'; break } }
$cpu = New-Object Collections.Generic.List[string]; $viejo = @{}; $ant = Get-Date; $t0 = $ant; $primera = $true
while ($p -and -not $p.HasExited) {
    Start-Sleep 10
    try {
        $p.Refresh(); $ya = Get-Date; $s = ($ya - $ant).TotalSeconds; $ant = $ya; $l = @(); $total = 0
        foreach ($h in $p.Threads) { try { $x = $h.TotalProcessorTime.TotalSeconds } catch { continue }; $v = if ($viejo.ContainsKey($h.Id)) { $x - $viejo[$h.Id] } else { 0 }; $viejo[$h.Id] = $x; $total += $v; $l += [pscustomobject]@{ Id = $h.Id; P = [int](100 * $v / $s) } }
        if (-not $primera) { $cpu.Add("$($ya.ToString('HH:mm:ss')) CPU de Portal: $([int](100 * $total / $s)) % de un nucleo; hilos: $((($l | Sort-Object P -Descending | Select-Object -First 5) | ForEach-Object { "$($_.Id) $($_.P) %" }) -join ', '); memoria $([int]($p.WorkingSet64 / 1MB)) MB") }
        $primera = $false
    } catch { }
}
Di "Portal abierto $([int]((Get-Date) - $t0).TotalSeconds) s"
$cpu | Add-Content $sal -Encoding UTF8
@(Lineas $reg | Select-Object -Skip $antes | Where-Object { $_ -match 'hl2.*(ritmo|modo|no se puede|sin memoria|presentar|sitio 3)|recupera la pantalla|fluidez|sin memoria|NO SE|modo: (poner|visible)|ensenar|cambia la pantalla|SetDisplayMode' } | Select-Object -Last 500) | Add-Content $sal -Encoding UTF8
$r = Read-Host 'Portal: 1 = se ve bien, 2 = rayas, 3 = negro, 4 = se cierra, 5 = otra cosa.  Escribe el numero'; Di "Portal: $r"
Write-Host ''; Write-Host 'LISTO.  Mandame resultado.txt.' -ForegroundColor Green
