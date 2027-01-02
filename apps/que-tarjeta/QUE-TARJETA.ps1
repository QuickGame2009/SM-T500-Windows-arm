# Dice si un juego de Steam dibuja con la GPU o con el procesador, y recoge lo que hace falta para saber por que.  No cambia nada ni reinicia.
$ErrorActionPreference = 'Continue'; $aqui = $PSScriptRoot; Set-Location $aqui; $W = $env:windir; $t = "$aqui\t"; $sal = "$t\resultado.txt"
Remove-Item "$aqui\tarjeta.zip", $t -Recurse -Force -ErrorAction SilentlyContinue; New-Item -ItemType Directory $t -Force | Out-Null
function Di($x) { Write-Host $x; Add-Content $sal $x -Encoding UTF8 }
function Apunta($x) { Add-Content $sal $x -Encoding UTF8 }
function Juego { Get-Process -ErrorAction SilentlyContinue | Where-Object { $_.Path -match '\\steamapps\\common\\' -and $_.Path -notmatch 'Redist|CrashHandler|\\SteamVR\\' } | Select-Object -First 1 }
function Maquina($f) { try { $s = [IO.File]::Open($f, 'Open', 'Read', 'ReadWrite, Delete'); $b = New-Object byte[] 4096; $null = $s.Read($b, 0, 4096); $s.Close(); '{0:X4}' -f [BitConverter]::ToUInt16($b, [BitConverter]::ToInt32($b, 60) + 4) } catch { "$_" } }
Di "QUE TARJETA, $(Get-Date -Format 'yyyy-MM-dd HH:mm'), encendida $((Get-CimInstance Win32_OperatingSystem).LastBootUpTime.ToString('dd HH:mm'))"
Apunta '#### DLL'
foreach ($f in 'System32\T500D3D.dll', 'System32\T500D3D_arm64.dll', 'System32\T500D3D_x64.dll', 'SysWOW64\T500D3D.dll') {
    $i = Get-Item "$W\$f" -ErrorAction SilentlyContinue
    if ($i) { Apunta "  $f $($i.Length) $(Maquina $i.FullName) $((Get-FileHash $i.FullName).Hash.Substring(0, 16)) $($i.LastWriteTime.ToString('dd HH:mm'))"; icacls $i.FullName | Select-Object -SkipLast 2 | ForEach-Object { Apunta "      $_" } } else { Di "  FALTA $f" }
}
Apunta '#### Tarjetas en el registro'
Get-ChildItem 'HKLM:\SYSTEM\CurrentControlSet\Control\Class\{4d36e968-e325-11ce-bfc1-08002be10318}' -ErrorAction SilentlyContinue | ForEach-Object { Apunta "  $($_.PSChildName) $($_.GetValue('DriverDesc')) | $($_.GetValue('UserModeDriverName') -join ', ') | $($_.GetValue('UserModeDriverNameWow') -join ', ')" }
Get-PnpDevice -Class Display -ErrorAction SilentlyContinue | ForEach-Object { Apunta "  $($_.Status) $($_.Problem) $($_.FriendlyName) $($_.Service)" }
foreach ($k in 'HKCU:\Software\Microsoft\DirectX\UserGpuPreferences', 'HKLM:\SOFTWARE\Microsoft\DirectX', 'HKLM:\SOFTWARE\Microsoft\Direct3D', 'HKCU:\Software\Microsoft\Direct3D', 'HKLM:\SYSTEM\CurrentControlSet\Services\T500Display\Parameters') { $g = Get-Item $k -ErrorAction SilentlyContinue; if ($g) { Apunta "  $k"; foreach ($v in $g.GetValueNames()) { Apunta "      $v = $($g.GetValue($v) -join ',')" } } }
Apunta "  once.txt: $((Get-Content "$W\T500Gpu\once.txt" -ErrorAction SilentlyContinue) -join ' | ')"
Di '#### Direct3D sin ningun juego'
$env:T500_DICE = '1'
foreach ($a in 'arm64', 'x64', 'x86') {
    $q = Start-Process "$aqui\cubo-$a.exe" -ArgumentList "/tarjeta /prueba t\$a.txt" -WorkingDirectory $aqui -PassThru -RedirectStandardError "$t\$a.err"; $null = $q.Handle
    if (-not $q.WaitForExit(60000)) { $q.Kill(); Di "  $a`: NO ACABA" }
    $l = @(Get-Content "$t\$a.txt" -ErrorAction SilentlyContinue)
    Di "  programas $a`: $(if ($l -cmatch '^DIRECT3D EN LA ADRENO: nivel') { 'con la GPU' } else { 'SIN LA GPU' }) (salida $($q.ExitCode))"
    $l + @(Get-Content "$t\$a.err" -ErrorAction SilentlyContinue) | ForEach-Object { Apunta "      $_" }
}
Remove-Item Env:\T500_DICE
Write-Host ''; Write-Host 'Ahora abre Mini Metro desde Steam y espera al menu.' -ForegroundColor Green
$t0 = Get-Date; while (-not ($p = Juego) -and ((Get-Date) - $t0).TotalMinutes -lt 15) { Start-Sleep 1 }
if ($p) {
    Write-Host 'Visto.  Medio minuto...'; if (-not $env:T500_PRUEBA) { Start-Sleep 30 }
    $p = Juego
    if ($p) {
        $c0 = $p.CPU; Start-Sleep 5; $p.Refresh(); $mod = @($p.Modules | ForEach-Object { $_.FileName })
        Di "#### $($p.Path) ($(Maquina $p.Path)): $([int](20 * ($p.CPU - $c0))) % de un nucleo, $([int]($p.WorkingSet64 / 1MB)) MB"
        $nuestra = @($mod -match 'T500D3D'); $warp = @($mod -match 'd3d10warp')
        Di $(if ($nuestra -and -not $warp) { 'EL JUEGO DIBUJA CON LA GPU' } elseif ($nuestra) { 'EL JUEGO TIENE CARGADAS LAS DOS COSAS, LA GPU Y LA DE DIBUJAR CON EL PROCESADOR' } elseif ($warp) { 'EL JUEGO DIBUJA CON EL PROCESADOR, SIN LA GPU' } elseif ($mod.Count -lt 10) { "no puedo ver lo que tiene cargado ($($mod.Count))" } else { 'NO SE SABE: ni la GPU ni la otra' })
        $mod | Where-Object { $_ -match 'T500|d3d|dxgi|overlay|opengl|vulkan|warp' -or $_ -notmatch '\\Windows\\' } | ForEach-Object { Apunta "      $_" }
        Get-ChildItem (Split-Path $p.Path) -File | ForEach-Object { Apunta "      en la carpeta: $($_.Name) $($_.Length)" }
        $o = (Get-CimInstance Win32_Process -Filter "ProcessId=$($p.Id)").CommandLine; Apunta "      orden: $o"
    } else { Di 'El juego se ha cerrado.' }
} else { Di 'No se ha abierto ningun juego.' }
Get-ChildItem "$env:USERPROFILE\AppData\LocalLow" -Recurse -Include Player.log -ErrorAction SilentlyContinue | Sort-Object LastWriteTime | Select-Object -Last 1 | ForEach-Object { Copy-Item $_.FullName "$t\Player.log" }
foreach ($n in 'T500Completa', 'T500Display', 'T500Gpu') { try { $s = New-Object IO.FileStream "$W\$n.log", 'Open', 'Read', 'ReadWrite, Delete'; $r = New-Object IO.StreamReader $s; $x = $r.ReadToEnd() -split "`r?`n"; $r.Close(); $x | Select-Object -Last 3000 | Set-Content "$t\$n.log" -Encoding UTF8 } catch { Apunta "$n.log: $_" } }
Get-WinEvent -FilterHashtable @{ LogName = 'Application'; Id = 1000, 1001; StartTime = (Get-Date).AddHours(-24) } -ErrorAction SilentlyContinue | Where-Object { $_.Message -match 'T500|d3d|dxgi|steamapps|dwm' } | Select-Object -First 15 | ForEach-Object { Apunta "  $($_.TimeCreated.ToString('dd HH:mm:ss')) $(($_.Message -replace '\s+', ' ').Substring(0, [Math]::Min(400, $_.Message.Length / 2)))" }
Compress-Archive "$t\*" "$aqui\tarjeta.zip" -Force; Remove-Item $t -Recurse -Force
Write-Host ''; Write-Host 'LISTO.  Ya puedes cerrar el juego.  Mandame tarjeta.zip' -ForegroundColor Green
