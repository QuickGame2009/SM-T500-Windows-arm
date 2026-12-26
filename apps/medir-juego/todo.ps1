# Brillo de Windows, OpenGL con hilo propio y nucleos rapidos.  Primer doble clic: instala y reinicia.  Segundo: prueba el brillo y OpenGL, y mide Half-Life.
$ErrorActionPreference = 'Continue'
$aqui = $PSScriptRoot; $sal = "$aqui\todo.txt"; $marca = "$env:windir\T500Gpu\instalado-brillo.txt"; $dib = "$env:windir\T500Completa.log"
function Di($t) { Write-Host $t; Add-Content -Path $sal -Value $t -Encoding UTF8 }
$todos = @('T500Display')
function Trae($d) { [regex]::Match((Get-Content "$aqui\$d\$d.inf" -Raw), 'DriverVer\s*=\s*[\d/]+\s*,\s*([\d.]+)').Groups[1].Value }
function Puesto($d) { $v = Get-PnpDevice -PresentOnly -ErrorAction SilentlyContinue | Where-Object Service -eq $d | Select-Object -First 1; if ($v) { "$((Get-PnpDeviceProperty -InstanceId $v.InstanceId -KeyName DEVPKEY_Device_DriverVersion).Data) $($v.Status)" } else { 'no esta' } }
function Memoria { $o = Get-CimInstance Win32_OperatingSystem; Di "memoria libre $([int]($o.FreePhysicalMemory / 1024)) de $([int]($o.TotalVisibleMemorySize / 1024)) MB; reservada $([int](($o.TotalVirtualMemorySize - $o.FreeVirtualMemory) / 1024)) de $([int]($o.TotalVirtualMemorySize / 1024)) MB" }
$arranque = (Get-CimInstance Win32_OperatingSystem).LastBootUpTime; $este = ($todos | ForEach-Object { (Get-FileHash "$aqui\$_\$_.sys").Hash.Substring(0, 12) }) -join ' '
$m = @(Get-Content $marca -ErrorAction SilentlyContinue); $segunda = $m.Count -ge 2 -and $m[0] -eq $este
if ($segunda -and $m[1] -eq $arranque.ToString('yyyyMMddHHmmss')) { Write-Host 'Falta reiniciar. Guarda lo que tengas abierto y pulsa Intro para reiniciar.' -ForegroundColor Yellow; Read-Host | Out-Null; shutdown /r /t 3; exit }
if (-not $segunda) {
    Set-Content -Path $sal -Value "Brillo y OpenGL, $(Get-Date -Format 'yyyy-MM-dd HH:mm')" -Encoding UTF8
    Memoria
    while (Get-Process hl, steam -ErrorAction SilentlyContinue) { Write-Host 'Cierra Half-Life y Steam del todo (icono junto al reloj, Salir) y pulsa Intro.' -ForegroundColor Yellow; Read-Host | Out-Null }
    Di '######## INSTALAR'
    $c = 'HKLM:\SYSTEM\CurrentControlSet\Control\Class\' + (Get-ItemProperty 'HKLM:\SYSTEM\CurrentControlSet\Enum\ACPI\SMTA0007\0').Driver; $par = 'HKLM:\SYSTEM\CurrentControlSet\Services\T500Display\Parameters'
    $nom = 'UserModeDriverName', 'UserModeDriverNameWow', 'InstalledDisplayDrivers', 'OpenGLDriverName', 'OpenGLVersion', 'OpenGLFlags', 'OpenGLDriverNameWow', 'OpenGLVersionWow', 'OpenGLFlagsWow'; $val = @{}
    foreach ($n in $nom) { $val[$n] = (Get-ItemProperty $c).$n }; $com = (Get-ItemProperty $par).Completa; $arr = (Get-ItemProperty $par).Arranque
    Di "tarjeta entera: $com, arranque $arr, $($val.UserModeDriverName -join ' ')"
    foreach ($f in Get-ChildItem "$aqui\System32\*.dll", "$aqui\SysWOW64\*.dll") {
        $dll = "$env:windir\$($f.Directory.Name)\$($f.Name)"
        Copy-Item $f.FullName "$dll.nuevo" -Force -ErrorAction SilentlyContinue
        if ((Get-FileHash "$dll.nuevo" -ErrorAction SilentlyContinue).Hash -ne (Get-FileHash $f.FullName).Hash) { Di "$($f.Name): NO SE HA COPIADO: $($Error[0]). No reinicies: mandame todo.txt"; exit 1 }
        Remove-Item "$dll.viejo*" -ErrorAction SilentlyContinue; $v = "$dll.viejo$(Get-Random)"
        if (Test-Path $dll) { Move-Item $dll $v -ErrorAction SilentlyContinue }
        Move-Item "$dll.nuevo" $dll -Force -ErrorAction SilentlyContinue
        if (-not (Test-Path $dll)) { Move-Item $v $dll }
        icacls $dll /grant '*S-1-15-2-1:(RX)' '*S-1-15-2-2:(RX)' /q | Out-Null
        Di "$($f.Directory.Name)\$($f.Name): $(if ((Get-FileHash $dll).Hash -eq (Get-FileHash $f.FullName).Hash) { 'puesta' } else { 'SE QUEDA LA DE ANTES' })"
    }
    foreach ($d in $todos) {
        Di "$d ($(Puesto $d) -> $(Trae $d))"
        foreach ($f in Get-ChildItem "$aqui\$d\*.cer") { certutil -f -addstore Root $f.FullName | Out-Null; certutil -f -addstore TrustedPublisher $f.FullName | Out-Null }
        pnputil /add-driver "$aqui\$d\$d.inf" /install | Where-Object { $_.Trim() } | ForEach-Object { Di "  $_" }
        if ($LASTEXITCODE -notin 0, 259, 3010, 1641) { Di "  FALLO $LASTEXITCODE. No reinicies: mandame todo.txt"; exit 1 }
    }
    Start-Sleep 4
    $c = 'HKLM:\SYSTEM\CurrentControlSet\Control\Class\' + (Get-ItemProperty 'HKLM:\SYSTEM\CurrentControlSet\Enum\ACPI\SMTA0007\0').Driver      # que Windows no haya quitado lo de la tarjeta entera
    foreach ($n in $nom) { if ($null -ne $val[$n] -and $null -eq (Get-ItemProperty $c).$n) { New-ItemProperty $c $n -PropertyType $(if ($val[$n] -is [int]) { 'DWord' } else { 'MultiString' }) -Value $val[$n] -Force | Out-Null; Di "repuesto $n" } }
    if ($null -ne $com) { Set-ItemProperty $par Completa $com -Type DWord }; if ($null -ne $arr) { Set-ItemProperty $par Arranque $arr -Type DWord }
    Set-Content $marca $este, $arranque.ToString('yyyyMMddHHmmss') -Encoding ASCII
    Write-Host ''; Write-Host 'PUESTO. Guarda lo que tengas abierto: ahora hay que reiniciar. Despues, abre OTRA VEZ este mismo archivo.' -ForegroundColor Green
    Write-Host 'Pulsa Intro para reiniciar.'; Read-Host | Out-Null
    shutdown /r /t 3; exit
}
Di "######## DESPUES, $(Get-Date -Format 'HH:mm'), encendida desde $($arranque.ToString('HH:mm'))"; foreach ($d in $todos) { Di "$d $(Puesto $d)" }
Memoria
Di '==== brillo'
$reg = 'HKLM:\SOFTWARE\T500Brillo'; $era = (Get-ItemProperty $reg -ErrorAction SilentlyContinue).Brillo
try {
    $b = Get-CimInstance -Namespace root/wmi -ClassName WmiMonitorBrightness -ErrorAction Stop; $m = Get-CimInstance -Namespace root/wmi -ClassName WmiMonitorBrightnessMethods -ErrorAction Stop
    Di "Windows tiene barra de brillo: ahora $($b.CurrentBrightness) %, $($b.Level.Count) niveles; la bandeja, $era %"
    foreach ($v in 20, 80, 50) { Invoke-CimMethod -InputObject $m -MethodName WmiSetBrightness -Arguments @{ Timeout = [uint32]1; Brightness = [byte]$v } | Out-Null; Start-Sleep 1; Di "  pido $v %: al panel van $((Get-ItemProperty $reg).Brillo) %" }
    if ($null -ne $era) { Invoke-CimMethod -InputObject $m -MethodName WmiSetBrightness -Arguments @{ Timeout = [uint32]1; Brightness = [byte]$era } | Out-Null }
} catch { Di "Windows NO tiene barra de brillo: $($_.Exception.Message)" }
Get-Content "$env:windir\T500Display.log", $dib -ErrorAction SilentlyContinue | Where-Object { $_ -match 'brillo:' } | Select-Object -Last 15 | ForEach-Object { Di "  $_" }
Get-PnpDevice -Class Monitor -PresentOnly -ErrorAction SilentlyContinue | ForEach-Object { Di "  monitor: $($_.FriendlyName) $($_.Status) $($_.InstanceId)" }
Di '==== OpenGL (cubos por segundo)'
Remove-Item "$aqui\cubo*" -Force -ErrorAction SilentlyContinue
$casos = @(('viejo sin hilo', '0', '2', '/viejo'), ('viejo con hilo', '1', '2', '/viejo'), ('suave 1 muestra', '1', '1', '/suave'), ('suave 2 muestras', '1', '2', '/suave'), ('suave 4 muestras', '1', '4', '/suave'), ('meneo', '1', '2', '/meneo'))
foreach ($a in 'x86', 'x64', 'arm64') { $n = 0; foreach ($c in $casos) {
    if ($a -ne 'x86' -and $n -ge 2) { break }
    $f = "cubo-$a-$n.txt"; $n++; $env:T500_HILOS = $c[1]; $env:T500_MUESTRAS = $c[2]
    $p = Start-Process "$aqui\programas\T500Cubo-$a.exe" -ArgumentList "60 $($c[3]) /prueba $f" -WorkingDirectory $aqui -PassThru -RedirectStandardError "$aqui\cubo-err.txt"; $null = $p.Handle
    if (-not $p.WaitForExit(60000)) { $p.Kill(); Di "$a, $($c[0]): NO ACABA"; continue }
    $t = Get-Content "$aqui\$f" -ErrorAction SilentlyContinue | Select-Object -First 1; $im = if (Test-Path "$aqui\$f.bmp") { (Get-FileHash "$aqui\$f.bmp").Hash.Substring(0, 8) }
    Di ('{0}, {1}: {2}; imagen {3}; salida {4} {5}' -f $a, $c[0], [regex]::Match("$t", '[\d.]+ imagenes por segundo').Value, $im, $p.ExitCode, (Get-Content "$aqui\cubo-err.txt" -ErrorAction SilentlyContinue | Select-Object -First 1))
} }
Remove-Item Env:T500_HILOS, Env:T500_MUESTRAS
Remove-Item "$aqui\cubo-x64*.bmp", "$aqui\cubo-arm64*.bmp" -ErrorAction SilentlyContinue
Write-Host ''; Write-Host 'Ahora mueve la barra de brillo: Configuracion, Sistema, Pantalla (o el panel de red y volumen, junto al reloj).' -ForegroundColor Green
Di "la barra de brillo: $(Read-Host 'Como va? 1 = bien, 2 = sale pero no cambia, 3 = no sale, 4 = va a saltos')"
& "$aqui\medir-solo.ps1"
Compress-Archive -Update -DestinationPath "$aqui\resultado.zip" -Path @(Get-ChildItem "$aqui\todo.txt", "$aqui\cubo*" | ForEach-Object FullName)
