# Direct3D 9 en la Adreno.  1: instala y reinicia.  2: lo prueba.  3: despues de jugar, recoge los registros.
param([switch]$Quitar)
$ErrorActionPreference = 'Continue'
$aqui = $PSScriptRoot; $sal = "$aqui\resultado.txt"; $marca = "$env:windir\T500Gpu\instalado-nueve.txt"
function Di($t) { Write-Host $t; Add-Content -Path $sal -Value $t -Encoding UTF8 }
function Clase { 'HKLM:\SYSTEM\CurrentControlSet\Control\Class\' + (Get-ItemProperty 'HKLM:\SYSTEM\CurrentControlSet\Enum\ACPI\SMTA0007\0').Driver }
function Nueve($si) { New-ItemProperty 'HKLM:\SYSTEM\CurrentControlSet\Services\T500Display\Parameters' SinNueve -PropertyType DWord -Value $(if ($si) { 0 } else { 1 }) -Force | Out-Null; foreach ($n in 'UserModeDriverName', 'UserModeDriverNameWow') { New-ItemProperty (Clase) $n -PropertyType MultiString -Value $(if ($si) { 'T500D3D.dll' } else { '<>' }), 'T500D3D.dll', 'T500D3D.dll' -Force | Out-Null } }     # el primero es el de Direct3D 9
if ($Quitar) { Nueve $false; Write-Host 'QUITADO: Direct3D 9 vuelve a ser el de Windows, por software.  Reinicia la tablet.' -ForegroundColor Green; exit }
$arranque = (Get-CimInstance Win32_OperatingSystem).LastBootUpTime; $este = (Get-FileHash "$aqui\SysWOW64\T500D3D.dll").Hash.Substring(0, 16)
$todos = 'T500Rpm', 'T500Gpu', 'T500Display'
function Puesto($d) { $v = Get-PnpDevice -PresentOnly -ErrorAction SilentlyContinue | Where-Object Service -eq $d | Select-Object -First 1; if ($v) { "$((Get-PnpDeviceProperty -InstanceId $v.InstanceId -KeyName DEVPKEY_Device_DriverVersion).Data) $($v.Status)" } else { 'no esta' } }
function Fin($t, $color) {
    Remove-Item "$aqui\juego-*" -Force -ErrorAction SilentlyContinue; $n = 0
    Get-ChildItem 'C:\Users\*\AppData\LocalLow\*\*\Player*.log' -ErrorAction SilentlyContinue | Where-Object LastWriteTime -gt $arranque | ForEach-Object { $n++; Copy-Item $_.FullName "$aqui\juego-$n-$($_.Name)" }
    foreach ($f in 'T500Gpu.log', 'T500Completa.log', 'T500Display.log') { $l = @(Get-Content "$env:windir\$f" -ErrorAction SilentlyContinue); @($l | Where-Object { $_ -match 'd3d9|directa|dwm ensena|cambia la pantalla|cambia de imagen|poner|ensenar|INVENTARIO|sin memoria' } | Select-Object -Last 400) + '========' + @($l | Select-Object -Last 900) | Set-Content "$aqui\juego-$f" }
    Get-WinEvent -FilterHashtable @{ LogName = 'Application', 'System'; StartTime = $arranque; Level = 1, 2, 3 } -ErrorAction SilentlyContinue | Where-Object { $_.Id -in 1000, 1002, 4101 -or $_.ProviderName -match 'Dwm|Desktop Window|Display' } | Select-Object -First 25 | ForEach-Object { $m = $_.Message -replace '\s+', ' '; Di "  $($_.TimeCreated.ToString('HH:mm:ss')) $($_.ProviderName) $($_.Id) $($m.Substring(0, [Math]::Min(400, $m.Length)))" }
    Compress-Archive -Force -DestinationPath "$aqui\resultado.zip" -Path @(Get-ChildItem "$aqui\resultado.txt", "$aqui\juego-*", "$aqui\prueba-*.raw" -ErrorAction SilentlyContinue | ForEach-Object FullName)
    Write-Host ''; Write-Host $t -ForegroundColor $color; Write-Host 'Mandame resultado.zip.' -ForegroundColor Green; exit
}
$m = @(Get-Content $marca -ErrorAction SilentlyContinue)
if ($m.Count -ge 2 -and $m[0] -eq $este -and $m[1] -eq $arranque.ToString('yyyyMMddHHmmss')) { Write-Host 'Falta reiniciar.  Guarda tus cosas.' -ForegroundColor Yellow; Read-Host 'Pulsa Intro para reiniciar' | Out-Null; shutdown /r /t 3; exit }
if ($m.Count -lt 2 -or $m[0] -ne $este) {
    Remove-Item "$aqui\resultado.*", "$aqui\prueba-*", "$aqui\entera.*" -Force -ErrorAction SilentlyContinue
    Di "DIRECT3D 9, $(Get-Date -Format 'yyyy-MM-dd HH:mm'), encendida desde $($arranque.ToString('HH:mm'))"; Di '######## INSTALAR'
    while (Get-Process hl, steam, MiniMetro, limbo -ErrorAction SilentlyContinue) { Write-Host 'Cierra los juegos y Steam del todo (icono junto al reloj, Salir) y pulsa Intro.' -ForegroundColor Yellow; Read-Host | Out-Null }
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
    Nueve $true; Di "driver de Direct3D 9: $((Get-ItemProperty (Clase)).UserModeDriverName -join ', ')"
    Set-Content $marca $este, $arranque.ToString('yyyyMMddHHmmss') -Encoding ASCII
    Write-Host ''; Write-Host 'PUESTO.  Guarda tus cosas: hay que reiniciar.  Despues abre OTRA VEZ este archivo.' -ForegroundColor Green
    Read-Host 'Pulsa Intro para reiniciar' | Out-Null; shutdown /r /t 3; exit
}
if (-not (Test-Path "$aqui\prueba-x86.txt")) {
    Di "######## PRUEBA, $(Get-Date -Format 'HH:mm'), encendida desde $($arranque.ToString('HH:mm'))"; foreach ($d in $todos) { Di "$d $(Puesto $d)" }
    Write-Host 'Prueba de medio minuto: se abriran tres ventanas pequenas, una detras de otra, y al final un triangulo a pantalla completa 4 segundos.  No toques nada.' -ForegroundColor Yellow
    foreach ($a in 'arm64', 'x64', 'x86') {
        Di "---- $a"; Remove-Item "$aqui\prueba-$a.txt" -ErrorAction SilentlyContinue
        $p = Start-Process "$aqui\T500Nueve-$a.exe" -ArgumentList "/sal prueba-$a /compara microsoft.raw" -WorkingDirectory $aqui -PassThru; $null = $p.Handle
        if (-not $p.WaitForExit(60000)) { $p.Kill(); Di 'NO ACABA' }
        Get-Content "$aqui\prueba-$a.txt" -ErrorAction SilentlyContinue | ForEach-Object { Di "  $_" }
    }
    Di '---- pantalla completa'; Remove-Item "$aqui\entera.txt" -ErrorAction SilentlyContinue
    $p = Start-Process "$aqui\T500Nueve-x86.exe" -ArgumentList '/sal entera /entera' -WorkingDirectory $aqui -PassThru; $null = $p.Handle
    if (-not $p.WaitForExit(20000)) { $p.Kill(); Di 'NO ACABA' }
    Get-Content "$aqui\entera.txt" -ErrorAction SilentlyContinue | ForEach-Object { Di "  $_" }
    Di "se ha visto: $(Read-Host 'Has visto el triangulo y el cubo ocupando toda la pantalla?  1 = si, 2 = negro, 3 = otra cosa')"
    if (-not (Test-Path "$aqui\prueba-x86.txt")) { Set-Content "$aqui\prueba-x86.txt" 'nada' }
    Remove-Item "$aqui\prueba-arm64.raw", "$aqui\prueba-x64.raw" -ErrorAction SilentlyContinue
    Write-Host ''; Write-Host 'PROBADO.  Si tienes LIMBO, juega 5 minutos y abre OTRA VEZ este archivo.' -ForegroundColor Green
    $r = Read-Host 'Si no lo tienes, escribe 1 para acabar ya'
    if ($r -eq '1') { Fin 'LISTO.' Green }; exit
}
Di "######## DESPUES DE JUGAR, $(Get-Date -Format 'HH:mm'), encendida desde $($arranque.ToString('HH:mm'))"
Di "juego: $(Read-Host 'Que juego has probado?')"
Di "va: $(Read-Host 'Como va?  1 = bien, 2 = lento o a golpes, 3 = no se abre, 4 = se cierra o se bloquea, 5 = se ve mal, 6 = pantalla negra')"
$o = Get-CimInstance Win32_OperatingSystem; Di "RAM libre $([int]($o.FreePhysicalMemory / 1024)) de $([int]($o.TotalVisibleMemorySize / 1024)) MB"
Fin 'LISTO.' Green
