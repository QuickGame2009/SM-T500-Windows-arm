# El escritorio se cerraba al cambiar ventanas de tamano (dwm, C00001AD).  Primer doble clic: pone T500Gpu, T500Display y T500D3D, y reinicia.  Segundo: recoge como ha ido.
$ErrorActionPreference = 'Continue'
$aqui = $PSScriptRoot; $sal = "$aqui\resultado.txt"; $marca = "$env:windir\T500Gpu\instalado-escritorio.txt"; $dib = "$env:windir\T500Completa.log"
function Di($t) { Write-Host $t; Add-Content -Path $sal -Value $t -Encoding UTF8 }
$todos = 'T500Gpu', 'T500Display'
function Trae($d) { [regex]::Match((Get-Content "$aqui\$d\$d.inf" -Raw), 'DriverVer\s*=\s*[\d/]+\s*,\s*([\d.]+)').Groups[1].Value }
function Puesto($d) { $v = Get-PnpDevice -PresentOnly -ErrorAction SilentlyContinue | Where-Object Service -eq $d | Select-Object -First 1; if ($v) { "$((Get-PnpDeviceProperty -InstanceId $v.InstanceId -KeyName DEVPKEY_Device_DriverVersion).Data) $($v.Status)" } else { 'no esta' } }
function Memoria { $o = Get-CimInstance Win32_OperatingSystem; Di "memoria libre $([int]($o.FreePhysicalMemory / 1024)) de $([int]($o.TotalVisibleMemorySize / 1024)) MB; reservada $([int](($o.TotalVirtualMemorySize - $o.FreeVirtualMemory) / 1024)) de $([int]($o.TotalVirtualMemorySize / 1024)) MB" }
function Errores {      # que hacia el escritorio justo antes de cada error
    param($desde)
    Get-Content $dib -ErrorAction SilentlyContinue | Select-Object -Skip $desde | Where-Object { $_ -match 'dwm\.exe.*error para Direct3D|no se puede abrir|no se ha soltado|no suelta|sin memoria|no puedo mirar|VIVAS' } | Select-Object -Last 60 | ForEach-Object { Di "  $($_.Substring(0, [Math]::Min(220, $_.Length)))" }
}
$arranque = (Get-CimInstance Win32_OperatingSystem).LastBootUpTime; $este = ($todos | ForEach-Object { (Get-FileHash "$aqui\$_\$_.sys").Hash.Substring(0, 12) }) -join ' '
$m = @(Get-Content $marca -ErrorAction SilentlyContinue); $segunda = $m.Count -ge 2 -and $m[0] -eq $este
if ($segunda -and $m[1] -eq $arranque.ToString('yyyyMMddHHmmss')) { Write-Host 'Falta reiniciar. Guarda lo que tengas abierto y pulsa Intro para reiniciar.' -ForegroundColor Yellow; Read-Host | Out-Null; shutdown /r /t 3; exit }
if (-not $segunda) {
    Set-Content -Path $sal -Value "Escritorio, $(Get-Date -Format 'yyyy-MM-dd HH:mm')" -Encoding UTF8
    Memoria
    Di '######## INSTALAR'
    $c = 'HKLM:\SYSTEM\CurrentControlSet\Control\Class\' + (Get-ItemProperty 'HKLM:\SYSTEM\CurrentControlSet\Enum\ACPI\SMTA0007\0').Driver; $par = 'HKLM:\SYSTEM\CurrentControlSet\Services\T500Display\Parameters'
    $nom = 'UserModeDriverName', 'UserModeDriverNameWow', 'InstalledDisplayDrivers', 'OpenGLDriverName', 'OpenGLVersion', 'OpenGLFlags', 'OpenGLDriverNameWow', 'OpenGLVersionWow', 'OpenGLFlagsWow'; $val = @{}
    foreach ($n in $nom) { $val[$n] = (Get-ItemProperty $c).$n }; $com = (Get-ItemProperty $par).Completa; $arr = (Get-ItemProperty $par).Arranque
    Di "tarjeta entera: $com, arranque $arr, $($val.UserModeDriverName -join ' ')"
    foreach ($f in Get-ChildItem "$aqui\System32\*.dll", "$aqui\SysWOW64\*.dll") {
        $dll = "$env:windir\$($f.Directory.Name)\$($f.Name)"
        Copy-Item $f.FullName "$dll.nuevo" -Force -ErrorAction SilentlyContinue
        if ((Get-FileHash "$dll.nuevo" -ErrorAction SilentlyContinue).Hash -ne (Get-FileHash $f.FullName).Hash) { Di "$($f.Name): NO SE HA COPIADO: $($Error[0]). No reinicies: mandame resultado.txt"; exit 1 }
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
        if ($LASTEXITCODE -notin 0, 259, 3010, 1641) { Di "  FALLO $LASTEXITCODE. No reinicies: mandame resultado.txt"; exit 1 }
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
# quien tarda al cambiar de tamano una ventana normal: el programa, el escritorio (dwm), la GPU o el procesador
function Mide($que, $titulo, $modo, $nombre) {
    Di ''; Di "==== $que, $(if ($modo) { 'dedo' } else { 'raton' })"; $n0 = @(Get-Content $dib -ErrorAction SilentlyContinue).Count; $c0 = @{}; Get-Process | ForEach-Object { $c0[$_.Id] = $_.CPU }
    $t = Get-Date; $p = Start-Process "$aqui\T500CuboD3D.exe" -ArgumentList "/arrastra `"$titulo`" 6 $modo esquina" -WorkingDirectory $aqui -PassThru -NoNewWindow -RedirectStandardOutput "$aqui\mueve.txt"; if (-not $p.WaitForExit(30000)) { $p.Kill() }; $s = ((Get-Date) - $t).TotalSeconds
    Get-Content "$aqui\mueve.txt" -ErrorAction SilentlyContinue | ForEach-Object { Di "  $_" }
    Get-Process | Where-Object { $_.Id -ne $p.Id -and $_.CPU -and $c0.ContainsKey($_.Id) -and $_.CPU - $c0[$_.Id] -gt .3 } | Sort-Object { $c0[$_.Id] - $_.CPU } | Select-Object -First 6 | ForEach-Object { Di ('  procesador: {0} {1:N0} % de un nucleo' -f $_.Name, (100 * ($_.CPU - $c0[$_.Id]) / $s)) }
    Get-Content $dib -ErrorAction SilentlyContinue | Select-Object -Skip $n0 | Where-Object { $_ -match 'fluidez' } | Select-Object -Last 5 | ForEach-Object { Di "  $_" }
}
$libro = "$aqui\medir-t500.txt"; Set-Content $libro ((1..400 | ForEach-Object { "linea $_ de una prueba" }) -join "`r`n"); New-Item -ItemType Directory "$aqui\carpeta-t500" -Force | Out-Null; 1..60 | ForEach-Object { Set-Content "$aqui\carpeta-t500\archivo $_.txt" 'x' }
$lineas = @(Get-Content $dib -ErrorAction SilentlyContinue).Count
Write-Host 'Mido solo, 2 minutos. No toques la pantalla ni el raton.' -ForegroundColor Yellow
Di "transparencia: $((Get-ItemProperty 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Themes\Personalize').EnableTransparency)"; Start-Process notepad "`"$libro`""; Start-Process explorer "`"$aqui\carpeta-t500`""; Start-Sleep 15
foreach ($q in 'medir-t500', 'carpeta-t500') { foreach ($d in 'dedo', '') { Mide $q $q $d } }
Memoria
Get-Process notepad -ErrorAction SilentlyContinue | Where-Object MainWindowTitle -match 'medir-t500' | ForEach-Object { $_.CloseMainWindow() | Out-Null }; (New-Object -ComObject Shell.Application).Windows() | Where-Object { $_.LocationURL -match 'carpeta-t500' } | ForEach-Object { $_.Quit() }
Write-Host 'Espero 25 segundos a ver si la memoria vuelve...'; Start-Sleep 25; Memoria
Di '==== servicios de Windows que mas gastan'; Get-Process svchost | Sort-Object CPU -Descending | Select-Object -First 3 | ForEach-Object { $q = $_; Di ('  {0:N0} s de procesador, {1}: {2}' -f $q.CPU, $q.Id, ((Get-CimInstance Win32_Service -Filter "ProcessId=$($q.Id)").Name -join ', ')) }
Di '==== errores desde que se encendio'
Get-WinEvent -FilterHashtable @{ LogName = 'Application', 'System'; StartTime = $arranque; Level = 1, 2, 3 } -ErrorAction SilentlyContinue | Where-Object { $_.Message -match 'T500|dwm\.exe|Pantalla SM' -or $_.ProviderName -match 'Display|Dwm|Resource-Exhaustion|BugCheck' } | Select-Object -First 15 | ForEach-Object { $x = $_.Message -replace '\s+', ' '; Di ('  {0:HH:mm:ss} {1} {2}: {3}' -f $_.TimeCreated, $_.ProviderName, $_.Id, $x.Substring(0, [Math]::Min(300, $x.Length))) }
Errores $lineas
Di '==== quien gasta la memoria de la GPU'; Get-Content "$env:windir\T500Gpu.log" -ErrorAction SilentlyContinue | Select-String -Pattern 'MEMORIA|no se puede:|^\S+\s{2,}\S.*\(\d+\): \d+ MB en' | Select-Object -Last 70 | ForEach-Object { Di "  $($_.Line)" }
Di "T500Ventanas abiertos: $(@(Get-Process T500Ventanas -ErrorAction SilentlyContinue).Count)"
Di '==== T500Ventanas.txt'; Get-Content "$env:LOCALAPPDATA\T500Ventanas.txt" -ErrorAction SilentlyContinue | Select-Object -Last 60 | ForEach-Object { Di "  $_" }
Write-Host 'HECHO. Mandame resultado.txt. Ahora puedes probar Half-Life: consola, cl_showfps 1, y dime el numero.' -ForegroundColor Green
