# Juegos a pantalla completa sin copia.  1: instala y reinicia.  2: enciende el escritorio nuevo y comprueba que se ve.  3: recoge los registros.
param([switch]$Quitar, [switch]$Vigila)
$ErrorActionPreference = 'Continue'
$aqui = $PSScriptRoot; $sal = "$aqui\resultado.txt"; $lista = "$env:windir\T500Gpu\once.txt"; $marca = "$env:windir\T500Gpu\instalado-directa.txt"; $vale = "$env:windir\T500Gpu\directa-vale.txt"; $probando = "$env:windir\T500Gpu\directa-probando.txt"
function Di($t) { Write-Host $t; Add-Content -Path $sal -Value $t -Encoding UTF8 }
function Lista($si) {      # la DLL lee aqui que programas usan la version 11.1
    $l = @(Get-Content $lista -ErrorAction SilentlyContinue | Where-Object { $_.Trim() -and $_ -notmatch '^\s*dwm\.exe' }); if ($si) { $l += 'dwm.exe 1' }
    if ($l) { Set-Content $lista $l -Encoding ASCII } else { Remove-Item $lista -Force -ErrorAction SilentlyContinue }
}
function Escritorio { Stop-Process -Name dwm -Force -ErrorAction SilentlyContinue }      # Windows lo vuelve a abrir solo
function Tarea($si) {
    Unregister-ScheduledTask -TaskName T500Directa -Confirm:$false -ErrorAction SilentlyContinue
    if ($si) { Register-ScheduledTask -TaskName T500Directa -Force -User SYSTEM -RunLevel Highest -Action (New-ScheduledTaskAction -Execute powershell.exe -Argument "-NoProfile -ExecutionPolicy Bypass -File `"$aqui\directa.ps1`" -Vigila") -Trigger (New-ScheduledTaskTrigger -AtStartup) -Settings (New-ScheduledTaskSettingsSet -AllowStartIfOnBatteries -DontStopIfGoingOnBatteries) | Out-Null }
}
if ($Vigila) {      # como SYSTEM: si nadie dice que se ve bien, atras.  Tambien si la tablet se apago a mitad
    if (Test-Path $probando) { for ($i = 0; $i -lt 40 -and -not (Test-Path $vale); $i++) { Start-Sleep 1 }; if (-not (Test-Path $vale)) { Lista $false; Escritorio } ; Remove-Item $probando -Force }
    exit
}
if ($Quitar) { Lista $false; Escritorio; Tarea $false; Remove-Item $probando, $vale -Force -ErrorAction SilentlyContinue; Write-Host 'QUITADO: el escritorio vuelve a copiar la imagen de los juegos, como antes.' -ForegroundColor Green; exit }
$arranque = (Get-CimInstance Win32_OperatingSystem).LastBootUpTime; $este = (Get-FileHash "$aqui\T500Display\T500Display.sys").Hash.Substring(0, 16)
$todos = 'T500Rpm', 'T500Gpu', 'T500Display'
function Puesto($d) { $v = Get-PnpDevice -PresentOnly -ErrorAction SilentlyContinue | Where-Object Service -eq $d | Select-Object -First 1; if ($v) { "$((Get-PnpDeviceProperty -InstanceId $v.InstanceId -KeyName DEVPKEY_Device_DriverVersion).Data) $($v.Status)" } else { 'no esta' } }
function Fin($t, $color) {
    Remove-Item "$aqui\juego-*" -Force -ErrorAction SilentlyContinue; $n = 0
    Get-ChildItem 'C:\Users\*\AppData\LocalLow\*\*\Player*.log' -ErrorAction SilentlyContinue | Where-Object LastWriteTime -gt $arranque | ForEach-Object { $n++; Copy-Item $_.FullName "$aqui\juego-$n-$($_.Name)" }
    foreach ($f in 'T500Gpu.log', 'T500Rpm.log', 'T500Completa.log', 'T500Display.log') { $l = @(Get-Content "$env:windir\$f" -ErrorAction SilentlyContinue); @($l | Where-Object { $_ -match 'directa|dwm ensena|cambia la pantalla|interfaz|para la pantalla|cambia de imagen|RGBA|buses|mmxi|clk1|ensenar|INVENTARIO' } | Select-Object -Last 300) + '========' + @($l | Select-Object -Last 900) | Set-Content "$aqui\juego-$f" }
    Get-WinEvent -FilterHashtable @{ LogName = 'Application', 'System'; StartTime = $arranque; Level = 1, 2, 3 } -ErrorAction SilentlyContinue | Where-Object { $_.Id -in 1000, 1002, 4101 -or $_.ProviderName -match 'Dwm|Desktop Window|Display' } | Select-Object -First 25 | ForEach-Object { $m = $_.Message -replace '\s+', ' '; Di "  $($_.TimeCreated.ToString('HH:mm:ss')) $($_.ProviderName) $($_.Id) $($m.Substring(0, [Math]::Min(400, $m.Length)))" }
    Compress-Archive -Force -DestinationPath "$aqui\resultado.zip" -Path @(Get-ChildItem "$aqui\resultado.txt", "$aqui\juego-*" -ErrorAction SilentlyContinue | ForEach-Object FullName)
    Write-Host ''; Write-Host $t -ForegroundColor $color; Write-Host 'Mandame resultado.zip.' -ForegroundColor Green; exit
}
$m = @(Get-Content $marca -ErrorAction SilentlyContinue)
if ($m.Count -ge 2 -and $m[0] -eq $este -and $m[1] -eq $arranque.ToString('yyyyMMddHHmmss')) { Write-Host 'Falta reiniciar.  Guarda tus cosas.' -ForegroundColor Yellow; Read-Host 'Pulsa Intro para reiniciar' | Out-Null; shutdown /r /t 3; exit }
if ($m.Count -lt 2 -or $m[0] -ne $este) {
    Remove-Item "$aqui\resultado.*" -Force -ErrorAction SilentlyContinue
    Di "DIRECTA, $(Get-Date -Format 'yyyy-MM-dd HH:mm'), encendida desde $($arranque.ToString('HH:mm'))"; Di '######## INSTALAR'
    while (Get-Process hl, steam, MiniMetro -ErrorAction SilentlyContinue) { Write-Host 'Cierra los juegos y Steam del todo (icono junto al reloj, Salir) y pulsa Intro.' -ForegroundColor Yellow; Read-Host | Out-Null }
    Lista $false; Tarea $false; Remove-Item $probando, $vale -Force -ErrorAction SilentlyContinue
    $c = 'HKLM:\SYSTEM\CurrentControlSet\Control\Class\' + (Get-ItemProperty 'HKLM:\SYSTEM\CurrentControlSet\Enum\ACPI\SMTA0007\0').Driver; $par = 'HKLM:\SYSTEM\CurrentControlSet\Services\T500Display\Parameters'
    $nom = 'UserModeDriverName', 'UserModeDriverNameWow', 'InstalledDisplayDrivers', 'OpenGLDriverName', 'OpenGLVersion', 'OpenGLFlags', 'OpenGLDriverNameWow', 'OpenGLVersionWow', 'OpenGLFlagsWow'; $val = @{}
    foreach ($n in $nom) { $val[$n] = (Get-ItemProperty $c).$n }; $com = (Get-ItemProperty $par).Completa; $arr = (Get-ItemProperty $par).Arranque
    Di "tarjeta entera: $com, arranque $arr"
    foreach ($f in Get-ChildItem "$aqui\System32\*.dll", "$aqui\SysWOW64\*.dll") {
        $dll = "$env:windir\$($f.Directory.Name)\$($f.Name)"; $h = (Get-FileHash $f.FullName).Hash
        if ((Get-FileHash $dll -ErrorAction SilentlyContinue).Hash -eq $h) { continue }
        Copy-Item $f.FullName "$dll.nuevo" -Force -ErrorAction SilentlyContinue
        if ((Get-FileHash "$dll.nuevo" -ErrorAction SilentlyContinue).Hash -ne $h) { Di "$($f.Name): NO SE HA COPIADO: $($Error[0])"; Fin 'No reinicies.' Red }
        Remove-Item "$dll.viejo*" -ErrorAction SilentlyContinue; $v = "$dll.viejo$(Get-Random)"
        if (Test-Path $dll) { Move-Item $dll $v -ErrorAction SilentlyContinue }
        Move-Item "$dll.nuevo" $dll -Force -ErrorAction SilentlyContinue
        if (-not (Test-Path $dll)) { Move-Item $v $dll }
        icacls $dll /grant '*S-1-15-2-1:(RX)' '*S-1-15-2-2:(RX)' /q | Out-Null
        Di "$($f.Directory.Name)\$($f.Name): $(if ((Get-FileHash $dll).Hash -eq $h) { 'puesta' } else { 'SE QUEDA LA DE ANTES' })"
    }
    foreach ($d in $todos) {
        Di "$d $(Puesto $d)"
        foreach ($f in Get-ChildItem "$aqui\$d\*.cer") { certutil -f -addstore Root $f.FullName | Out-Null; certutil -f -addstore TrustedPublisher $f.FullName | Out-Null }
        pnputil /add-driver "$aqui\$d\$d.inf" /install | Where-Object { $_.Trim() } | ForEach-Object { Di "  $_" }
        if ($LASTEXITCODE -notin 0, 259, 3010, 1641) { Di "  FALLO $LASTEXITCODE"; Fin 'No reinicies.' Red }
    }
    Start-Sleep 4
    $c = 'HKLM:\SYSTEM\CurrentControlSet\Control\Class\' + (Get-ItemProperty 'HKLM:\SYSTEM\CurrentControlSet\Enum\ACPI\SMTA0007\0').Driver
    foreach ($n in $nom) { if ($null -ne $val[$n] -and $null -eq (Get-ItemProperty $c).$n) { New-ItemProperty $c $n -PropertyType $(if ($val[$n] -is [int]) { 'DWord' } else { 'MultiString' }) -Value $val[$n] -Force | Out-Null; Di "repuesto $n" } }
    if ($null -ne $com) { Set-ItemProperty $par Completa $com -Type DWord }; if ($null -ne $arr) { Set-ItemProperty $par Arranque $arr -Type DWord }
    Set-Content $marca $este, $arranque.ToString('yyyyMMddHHmmss') -Encoding ASCII
    Write-Host ''; Write-Host 'PUESTO.  Guarda tus cosas: hay que reiniciar.  Despues abre OTRA VEZ este archivo.' -ForegroundColor Green
    Read-Host 'Pulsa Intro para reiniciar' | Out-Null; shutdown /r /t 3; exit
}
if (-not (Test-Path $vale)) {
    Di "######## ESCRITORIO, $(Get-Date -Format 'HH:mm'), encendida desde $($arranque.ToString('HH:mm'))"; foreach ($d in $todos) { Di "$d $(Puesto $d)" }
    Write-Host 'La pantalla parpadeara un momento.  Si se queda negra o se ve mal, NO toques nada: en 40 segundos vuelve sola a como estaba.' -ForegroundColor Yellow
    Read-Host 'Pulsa Intro para empezar' | Out-Null
    Set-Content $probando 'si'; Tarea $true; Lista $true; Start-ScheduledTask -TaskName T500Directa; Escritorio; Start-Sleep 6
    $r = Read-Host 'Se ve bien y puedes mover las ventanas?  1 = si, 2 = no'
    if ($r -eq '1' -and (Test-Path $probando)) {
        Set-Content $vale 'si'; Start-Sleep 2; Tarea $false; Remove-Item $probando -Force -ErrorAction SilentlyContinue; Di "escritorio nuevo: bien; $((Get-Content $lista) -join ', ')"
        Write-Host ''; Write-Host 'LISTO.  Ahora juega 5 minutos a Mini Metro y abre OTRA VEZ este archivo.' -ForegroundColor Green; exit
    }
    Lista $false; Escritorio; Tarea $false; Remove-Item $probando -Force -ErrorAction SilentlyContinue
    Di "escritorio nuevo: NO ($r)"; Fin 'He dejado el escritorio como estaba.' Yellow
}
Di "######## DESPUES DE JUGAR, $(Get-Date -Format 'HH:mm'), encendida desde $($arranque.ToString('HH:mm')); $((Get-Content $lista -ErrorAction SilentlyContinue) -join ', ')"
Di "va: $(Read-Host 'Como va el juego?  1 = mejor que antes, 2 = igual, 3 = peor, 4 = se bloquea o se cierra, 5 = se ve mal (colores, rayas, parpadeo)')"
Di "minutos: $(Read-Host 'Cuantos minutos has jugado?')"
$o = Get-CimInstance Win32_OperatingSystem; Di "RAM libre $([int]($o.FreePhysicalMemory / 1024)) de $([int]($o.TotalVisibleMemorySize / 1024)) MB"
Fin 'LISTO.' Green
