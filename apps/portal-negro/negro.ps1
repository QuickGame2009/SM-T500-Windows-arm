# Portal en negro a 1280x768: pantalla completa con Direct3D 9Ex, como Portal, y lo que hace Windows por dentro (ETW).  No instala nada.
$ErrorActionPreference = 'Continue'
$aqui = $PSScriptRoot; $t = "$aqui\t"; $sal = "$t\resultado.txt"
Remove-Item "$aqui\resultado.zip", $t -Recurse -Force -ErrorAction SilentlyContinue; New-Item -ItemType Directory $t -Force | Out-Null
function Di($x) { Write-Host $x; Add-Content -Path $sal -Value $x -Encoding UTF8 }
function Lineas($f) {      # aunque el driver lo tenga abierto
    try { $s = New-Object IO.FileStream $f, 'Open', 'Read', 'ReadWrite, Delete'; $r = New-Object IO.StreamReader $s; $l = $r.ReadToEnd() -split "`r?`n"; $r.Close(); $l } catch { "NO SE PUEDE LEER $f`: $_" }
}
function Guarda($n, $cuantas) { foreach ($q in 'T500Completa', 'T500Display') { Lineas "$env:windir\$q.log" | Select-Object -Last $cuantas | Set-Content "$t\$q-$n.txt" -Encoding UTF8 } }
while (Get-Process hl2, limbo -ErrorAction SilentlyContinue) { Write-Host 'Cierra Portal y LIMBO y pulsa Intro.' -ForegroundColor Yellow; Read-Host | Out-Null }
Di "NEGRO, $(Get-Date -Format 'yyyy-MM-dd HH:mm')"
Write-Host 'Dos pruebas de unos 15 segundos.  Se vera un triangulo y un cubo en una esquina, con el resto negro: es lo correcto.' -ForegroundColor Green; Start-Sleep 4
foreach ($p in @('2000x1200, 9Ex', '/modo 2000 1200 /alfa /ex /tarda 3', 'bien'), @('1280x768, 9Ex', '/modo 1280 768 /alfa /ex /tarda 3', 'negro')) {
    $e = "$t\e.txt"
    logman start T500Negro -ets -p Microsoft-Windows-DxgKrnl 0xffffffffffffffff 4 -o "$t\$($p[2]).etl" -bs 256 -nb 16 64 -max 40 -mode Circular | Out-Null
    $x = Start-Process "$aqui\T500Nueve-x86.exe" $p[1] -WorkingDirectory $t -PassThru -NoNewWindow -RedirectStandardError $e; $null = $x.Handle
    $bien = $x.WaitForExit(40000); if (-not $bien) { $x.Kill() }; logman stop T500Negro -ets | Out-Null; Start-Sleep 2
    Di "==== $($p[0]): $(if ($bien) { "salida $($x.ExitCode)" } else { 'NO ACABA' })"
    Get-Content $e -ErrorAction SilentlyContinue | Add-Content $sal -Encoding UTF8; Remove-Item $e -ErrorAction SilentlyContinue
    $r = Read-Host 'Como se ha visto?  1 = triangulo y cubo bien, 2 = rayas, 3 = todo negro, 4 = otra cosa'; Di "visto: $r"
}
Guarda 'despues' 3000
Compress-Archive "$t\*" "$aqui\resultado.zip" -Force
if (Test-Path "$aqui\resultado.zip") { Remove-Item $t -Recurse -Force; Write-Host 'LISTO.  Mandame resultado.zip.' -ForegroundColor Green } else { Write-Host "No se ha podido hacer el zip: mandame lo que hay en la carpeta $t" -ForegroundColor Red }
