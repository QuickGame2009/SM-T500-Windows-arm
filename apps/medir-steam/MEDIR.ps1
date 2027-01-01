# Un juego de Steam de DirectX 11, tres veces: con el nivel 11_0, con el 10_1 y con las DLL de antes de DirectX 11.  Al acabar deja todo como estaba, con la DLL nueva.  No reinicia.
$ErrorActionPreference = 'Continue'; $aqui = $PSScriptRoot; $W = $env:windir; $t = "$aqui\t"; $sal = "$t\resultado.txt"
$reg = "$W\T500Completa.log"; $once = "$W\T500Gpu\once.txt"; $traza = 'C:\T500Traza'; $vieja = "$W\T500Gpu\d3d-anterior"; $nueva = "$aqui\windows"
Remove-Item "$aqui\resultado.zip", $t -Recurse -Force -ErrorAction SilentlyContinue; New-Item -ItemType Directory $t -Force | Out-Null
function Di($x) { Write-Host $x; Add-Content $sal $x -Encoding UTF8 }
function Lineas($f) { try { $s = New-Object IO.FileStream $f, 'Open', 'Read', 'ReadWrite, Delete'; $r = New-Object IO.StreamReader $s; $l = $r.ReadToEnd() -split "`r?`n"; $r.Close(); $l } catch { "NO SE PUEDE LEER $f`: $_" } }
function Juego { Get-Process -ErrorAction SilentlyContinue | Where-Object { $_.Path -match '\\steamapps\\common\\' -and $_.Path -notmatch 'Redist|CrashHandler|\\SteamVR\\' } | Select-Object -First 1 }
function Pon($de) {
    foreach ($f in 'System32\T500D3D_arm64.dll', 'System32\T500D3D_x64.dll', 'SysWOW64\T500D3D.dll') {
        $a = "$W\$f"; $h = (Get-FileHash "$de\$f" -ErrorAction SilentlyContinue).Hash
        if (-not $h) { Di "falta $de\$f"; return $false }
        if ((Get-FileHash $a).Hash -eq $h) { continue }
        Copy-Item "$de\$f" "$a.nuevo" -Force
        if ((Get-FileHash "$a.nuevo" -ErrorAction SilentlyContinue).Hash -ne $h) { Di "$f`: no se ha podido copiar"; return $false }
        Remove-Item "$a.viejo*" -ErrorAction SilentlyContinue; $v = "$a.viejo$(Get-Random)"; Move-Item $a $v -ErrorAction SilentlyContinue       # en uso se puede cambiar de nombre
        Move-Item "$a.nuevo" $a -Force -ErrorAction SilentlyContinue; if (-not (Test-Path $a)) { Move-Item $v $a }
        icacls $a /grant '*S-1-15-2-1:(RX)' '*S-1-15-2-2:(RX)' /q | Out-Null
        if ((Get-FileHash $a).Hash -ne $h) { Di "$f`: se queda la que habia"; return $false }
    }
    $true
}
$seg = if ($env:T500_PRUEBA) { 8 } else { 100 }
while (Juego) { Write-Host 'Cierra el juego y pulsa Intro.' -ForegroundColor Yellow; Read-Host | Out-Null }
$habia = if (Test-Path $once) { [IO.File]::ReadAllText($once) } else { $null }; $n = $null; $ini = Get-Date
Di "MEDIR UN JUEGO, $(Get-Date -Format 'yyyy-MM-dd HH:mm')"
New-Item $traza -ItemType Directory -Force | Out-Null; icacls $traza /grant '*S-1-1-0:(OI)(CI)F' /q | Out-Null; Remove-Item "$traza\*" -Recurse -Force -ErrorAction SilentlyContinue
try {
    Set-Content "$traza\mide.txt" 'si'; $k = 0
    foreach ($r in @('DirectX 11', $nueva), @('DirectX 10.1', $nueva), @('las DLL de antes', $vieja)) {
        $k++; Di ''; Di "#### $k`: $($r[0]), $(Get-Date -Format 'HH:mm:ss')"
        if (-not (Pon $r[1])) { Di 'esta vez no se puede'; continue }
        if ($k -eq 2) { if (-not $n) { break }; New-Item (Split-Path $once) -ItemType Directory -Force | Out-Null; Set-Content $once "$n 1" -Encoding ASCII } elseif ($k -eq 1) { Remove-Item $once -ErrorAction SilentlyContinue }
        $antes = @(Lineas $reg).Count
        Write-Host ''; Write-Host "VEZ $k DE 3.  Abre el juego desde Steam y juega normal, siempre en el mismo mapa." -ForegroundColor Green
        Write-Host 'Cuando suenen TRES pitidos (unos 2 minutos), cierra el juego.'
        $t0 = Get-Date; while (-not ($p = Juego)) { Start-Sleep 1; if (((Get-Date) - $t0).TotalMinutes -gt 20) { break } }
        if (-not $p) { Di 'no se ha abierto ningun juego'; break }
        $n = Split-Path $p.Path -Leaf; Di "$(Get-Date -Format 'HH:mm:ss') abierto $n"
        $t0 = Get-Date; while ((Juego) -and ((Get-Date) - $t0).TotalSeconds -lt ($seg + 20)) {
            $a = @{}; Get-Process | ForEach-Object { $a[$_.Id] = $_.CPU }; $c = [Diagnostics.Stopwatch]::StartNew(); Start-Sleep 10; $s = $c.Elapsed.TotalSeconds
            $q = Get-Process | Where-Object { $a.ContainsKey($_.Id) -and $_.CPU } | ForEach-Object { [pscustomobject]@{ N = $_.Name; V = 100 * ($_.CPU - $a[$_.Id]) / $s } } | Sort-Object V -Descending
            Di ('{0:HH:mm:ss} procesador (100 = un nucleo): {1}; libre {2:N0} MB' -f (Get-Date), (($q | Select-Object -First 5 | ForEach-Object { '{0} {1:N0}' -f $_.N, $_.V }) -join ', '), ((Get-CimInstance Win32_OperatingSystem).FreePhysicalMemory / 1024))
        }
        1..3 | ForEach-Object { try { [console]::Beep(880, 350) } catch {}; Start-Sleep -Milliseconds 200 }
        Write-Host 'Ya puedes cerrar el juego.' -ForegroundColor Green
        while (Juego) { Start-Sleep 1 }; Start-Sleep 2
        @(Lineas $reg | Select-Object -Skip $antes | Where-Object { $_ -match 'fluidez|sin memoria|no se puede' -or $_ -match [regex]::Escape($n) } | Select-Object -Last 120) | ForEach-Object { Add-Content $sal "  $_" -Encoding UTF8 }
        foreach ($f in Get-ChildItem "$traza\mide-*.txt") { Move-Item $f.FullName "$t\$k-$($f.Name)" -Force }
    }
} finally {
    Remove-Item "$traza\mide.txt" -Force -ErrorAction SilentlyContinue
    if ($null -ne $habia) { [IO.File]::WriteAllText($once, $habia) } else { Remove-Item $once -Force -ErrorAction SilentlyContinue }
    Di ''; Di "al acabar, la DLL nueva: $(if (Pon $nueva) { 'puesta' } else { 'NO SE HA PODIDO' })"
}
Get-ChildItem "$env:USERPROFILE\AppData\LocalLow" -Recurse -Include Player.log, output_log.txt -ErrorAction SilentlyContinue | Where-Object { $_.LastWriteTime -gt $ini } | ForEach-Object { Di "==== $($_.Name) de $(Split-Path (Split-Path $_.FullName) -Leaf)"; Lineas $_.FullName | Where-Object { $_ -match 'Direct3D|Version|Renderer|VRAM|Driver|Initialize|error|fail|shader' } | Select-Object -First 60 | ForEach-Object { Add-Content $sal "  $_" -Encoding UTF8 } }
Compress-Archive "$t\*" "$aqui\resultado.zip" -Force
Write-Host ''; Write-Host 'LISTO, todo apagado.  Mandame resultado.zip' -ForegroundColor Green; if (-not $env:T500_PRUEBA) { Read-Host 'Pulsa Intro para cerrar' }
