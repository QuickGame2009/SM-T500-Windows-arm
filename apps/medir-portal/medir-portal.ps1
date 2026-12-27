# Portal: en que se va la CPU y la GPU.  Pone la DLL de 32 bits (sin reiniciar) y, mientras se juega, compara cada 10 s: como antes, nucleos rapidos, otro hilo, y las dos cosas.  Al acabar lo apaga.
$ErrorActionPreference = 'Continue'
$aqui = $PSScriptRoot; $juego = 'hl2'; $mira = 'C:\T500Mira'; $traza = 'C:\T500Traza'; $reg = "$env:windir\T500Completa.log"; $t = "$aqui\t"; $sal = "$t\resultado.txt"
Remove-Item "$aqui\resultado.zip", $t -Recurse -Force -ErrorAction SilentlyContinue; New-Item -ItemType Directory $t -Force | Out-Null
function Di($x) { Write-Host $x; Add-Content -Path $sal -Value $x -Encoding UTF8 }
function Lineas($f) { try { $s = New-Object IO.FileStream $f, 'Open', 'Read', 'ReadWrite, Delete'; $r = New-Object IO.StreamReader $s; $l = $r.ReadToEnd() -split "`r?`n"; $r.Close(); $l } catch { "NO SE PUEDE LEER $f`: $_" } }
function Pita($n) { 1..$n | ForEach-Object { [console]::Beep(880, 350); Start-Sleep -Milliseconds 200 } }
function Quita { Remove-Item "$mira\hilo.txt", "$mira\gpu.txt", "$traza\mide.txt" -Force -ErrorAction SilentlyContinue }
while (Get-Process $juego, limbo -ErrorAction SilentlyContinue) { Write-Host 'Cierra Portal y LIMBO y pulsa Intro.' -ForegroundColor Yellow; Read-Host | Out-Null }
$ini = Get-Date; $antes = @(Lineas $reg).Count
Di "MEDIR PORTAL, $(Get-Date -Format 'yyyy-MM-dd HH:mm')"
$dll = "$env:windir\SysWOW64\T500D3D.dll"; $h = (Get-FileHash "$aqui\SysWOW64\T500D3D.dll").Hash
if ((Get-FileHash $dll).Hash -ne $h) {
    Copy-Item "$aqui\SysWOW64\T500D3D.dll" "$dll.nuevo" -Force
    if ((Get-FileHash "$dll.nuevo" -ErrorAction SilentlyContinue).Hash -ne $h) { Write-Host 'No se ha podido copiar la DLL.  Dimelo.' -ForegroundColor Red; exit }
    Remove-Item "$dll.viejo*" -ErrorAction SilentlyContinue; $v = "$dll.viejo$(Get-Random)"; Move-Item $dll $v
    Move-Item "$dll.nuevo" $dll -Force; if (-not (Test-Path $dll)) { Move-Item $v $dll }
    icacls $dll /grant '*S-1-15-2-1:(RX)' '*S-1-15-2-2:(RX)' /q | Out-Null
}
if ((Get-FileHash $dll).Hash -ne $h) { Di 'DLL de 32 bits: SE QUEDA LA DE ANTES'; Write-Host 'No se ha podido cambiar: reinicia y abrelo otra vez.' -ForegroundColor Red; exit }
Di 'DLL de 32 bits: puesta'
foreach ($c in $mira, $traza) { New-Item $c -ItemType Directory -Force | Out-Null; icacls $c /grant '*S-1-5-32-545:(OI)(CI)(M)' /q | Out-Null }
Remove-Item "$mira\*", "$traza\*", "$env:windir\T500Gpu\captura.txt" -Force -Recurse -ErrorAction SilentlyContinue
try {
    Set-Content "$mira\hilo.txt" 'si'; Set-Content "$traza\mide.txt" 'si'
    Write-Host ''; Write-Host 'Abre Portal desde Steam con estos parametros:   -fullscreen -w 1280 -h 768 +mat_vsync 0' -ForegroundColor Green
    Write-Host 'Entra en una partida y quedate QUIETO mirando una sala con cosas (no una pared).'
    Write-Host 'A los 4 minutos de abrirlo sonara UN pitido: sigue quieto.  Unos 2 minutos y medio despues sonaran TRES: ya puedes cerrar Portal.'
    $t0 = Get-Date; while (-not (Get-Process $juego -ErrorAction SilentlyContinue)) { Start-Sleep 1; if (((Get-Date) - $t0).TotalMinutes -gt 30) { Di 'Portal no se ha abierto'; break } }
    $t0 = Get-Date
    function Espera($s) { $f = (Get-Date).AddSeconds($s); while ((Get-Date) -lt $f) { if (-not (Get-Process $juego -ErrorAction SilentlyContinue)) { return $false }; Start-Sleep 1 }; $true }
    $sigue = Espera 240
    if ($sigue) {
        Pita 1; Di "$(Get-Date -Format 'HH:mm:ss') empieza"; $sigue = Espera 85
        foreach ($o in 'sysmem', 'gmem', 'nolrz', 'nada') { if (-not $sigue) { break }; Set-Content "$mira\gpu.txt" $o -Encoding ASCII; Di "$(Get-Date -Format 'HH:mm:ss') GPU: $o"; $sigue = Espera 13 }
        if ($sigue) { Set-Content "$mira\gpu.txt" 'traza' -Encoding ASCII; Di "$(Get-Date -Format 'HH:mm:ss') traza"; $sigue = Espera 4; Set-Content "$mira\gpu.txt" 'nada' -Encoding ASCII; Start-Sleep 2; Di "$(Get-Date -Format 'HH:mm:ss') fin" }
        Pita 3
    }
    if (-not $sigue) { Di "PORTAL SE HA CERRADO a los $([int]((Get-Date) - $t0).TotalSeconds) s" }
    Write-Host 'Ya puedes cerrar Portal.' -ForegroundColor Green
    while (Get-Process $juego -ErrorAction SilentlyContinue) { Start-Sleep 1 }
} finally { Quita }
Start-Sleep 1
@(Lineas $reg | Select-Object -Skip $antes | Where-Object { $_ -match 'hl2.*(ritmo|sin memoria|no se puede|crear .*sitio 3)|fluidez|NO SE|sin memoria' } | Select-Object -Last 400) | Set-Content "$t\registro.txt" -Encoding UTF8
@(Get-WinEvent -FilterHashtable @{ LogName = 'Application'; Id = 1000; StartTime = $ini } -ErrorAction SilentlyContinue | ForEach-Object { "CIERRE: $($_.Message -replace '\s+', ' ')" }) | Add-Content $sal -Encoding UTF8
foreach ($a in Get-ChildItem $mira, $traza -File) { try { $f = [IO.File]::Open($a.FullName, 'Open', 'Read', 'ReadWrite, Delete'); $g = [IO.File]::Create("$t\$($a.Name)"); $f.CopyTo($g); $g.Close(); $f.Close() } catch { Di "$($a.Name): $($_.Exception.Message)" } }
Compress-Archive "$t\*" "$aqui\resultado.zip" -Force
if (Test-Path "$aqui\resultado.zip") { Remove-Item $t -Recurse -Force; Write-Host ''; Write-Host 'LISTO, todo apagado.  Mandame resultado.zip.' -ForegroundColor Green } else { Write-Host "No se ha podido hacer el zip: mandame lo que hay en $t" -ForegroundColor Red }
