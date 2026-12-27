# LIMBO: compara en la misma escena, cada 10 s, con y sin el otro hilo, y apunta en que se va la CPU.  No instala nada: usa la DLL de dx9-rapido.
$ErrorActionPreference = 'Continue'
$aqui = $PSScriptRoot; $juego = 'limbo'; $mira = 'C:\T500Mira'; $traza = 'C:\T500Traza'; $reg = "$env:windir\T500Completa.log"; $t = "$aqui\t"; $sal = "$t\resultado.txt"
Remove-Item "$aqui\resultado.zip", $t -Recurse -Force -ErrorAction SilentlyContinue; New-Item -ItemType Directory $t -Force | Out-Null
function Di($x) { Write-Host $x; Add-Content -Path $sal -Value $x -Encoding UTF8 }
function Lineas($f) { try { $s = New-Object IO.FileStream $f, 'Open', 'Read', 'ReadWrite, Delete'; $r = New-Object IO.StreamReader $s; $l = $r.ReadToEnd() -split "`r?`n"; $r.Close(); $l } catch { "NO SE PUEDE LEER $f`: $_" } }
function Pita($n) { 1..$n | ForEach-Object { [console]::Beep(880, 350); Start-Sleep -Milliseconds 200 } }
function Quita { Remove-Item "$mira\hilo.txt", "$mira\sinhilo.txt", "$mira\gpu.txt", "$traza\mide.txt" -Force -ErrorAction SilentlyContinue }
while (Get-Process $juego, hl2 -ErrorAction SilentlyContinue) { Write-Host 'Cierra LIMBO y Portal y pulsa Intro.' -ForegroundColor Yellow; Read-Host | Out-Null }
$ini = Get-Date; $antes = @(Lineas $reg).Count
Di "MEDIR LIMBO, $(Get-Date -Format 'yyyy-MM-dd HH:mm')"
foreach ($c in $mira, $traza) { New-Item $c -ItemType Directory -Force | Out-Null; icacls $c /grant '*S-1-5-32-545:(OI)(CI)(M)' /q | Out-Null }
Remove-Item "$mira\*", "$traza\*", "$env:windir\T500Gpu\captura.txt" -Force -Recurse -ErrorAction SilentlyContinue
try {
    Set-Content "$traza\mide.txt" 'si'
    Write-Host ''; Write-Host 'Abre LIMBO (a pantalla completa).' -ForegroundColor Green
    Write-Host 'Entra en la partida, ve a un sitio con muchas cosas y deja al personaje QUIETO.'
    Write-Host 'A los 2 minutos de abrirlo sonara UN pitido: sigue quieto.  Un minuto y medio despues sonaran TRES: ya puedes cerrar LIMBO.'
    $t0 = Get-Date; while (-not (Get-Process $juego -ErrorAction SilentlyContinue)) { Start-Sleep 1; if (((Get-Date) - $t0).TotalMinutes -gt 30) { Di 'LIMBO no se ha abierto'; break } }
    $t0 = Get-Date
    function Espera($s) { $f = (Get-Date).AddSeconds($s); while ((Get-Date) -lt $f) { if (-not (Get-Process $juego -ErrorAction SilentlyContinue)) { return $false }; Start-Sleep 1 }; $true }
    $sigue = Espera 120
    if ($sigue) {
        Pita 1; Di "$(Get-Date -Format 'HH:mm:ss') empieza"; $sigue = Espera 90
        Pita 3
    }
    if (-not $sigue) { Di "LIMBO SE HA CERRADO a los $([int]((Get-Date) - $t0).TotalSeconds) s" }
    Write-Host 'Ya puedes cerrar LIMBO.' -ForegroundColor Green
    while (Get-Process $juego -ErrorAction SilentlyContinue) { Start-Sleep 1 }
} finally { Quita }
Start-Sleep 1
@(Lineas $reg | Select-Object -Skip $antes | Where-Object { $_ -match 'limbo.*(ritmo|sin memoria|no se puede|crear .*sitio 3)|fluidez|NO SE|sin memoria' } | Select-Object -Last 400) | Set-Content "$t\registro.txt" -Encoding UTF8
@(Get-WinEvent -FilterHashtable @{ LogName = 'Application'; Id = 1000; StartTime = $ini } -ErrorAction SilentlyContinue | ForEach-Object { "CIERRE: $($_.Message -replace '\s+', ' ')" }) | Add-Content $sal -Encoding UTF8
foreach ($a in Get-ChildItem $mira, $traza -File) { try { $f = [IO.File]::Open($a.FullName, 'Open', 'Read', 'ReadWrite, Delete'); $g = [IO.File]::Create("$t\$($a.Name)"); $f.CopyTo($g); $g.Close(); $f.Close() } catch { Di "$($a.Name): $($_.Exception.Message)" } }
Compress-Archive "$t\*" "$aqui\resultado.zip" -Force
if (Test-Path "$aqui\resultado.zip") { Remove-Item $t -Recurse -Force; Write-Host ''; Write-Host 'LISTO, todo apagado.  Mandame resultado.zip.' -ForegroundColor Green } else { Write-Host "No se ha podido hacer el zip: mandame lo que hay en $t" -ForegroundColor Red }
