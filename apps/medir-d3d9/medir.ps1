# En que se va la GPU en un juego de Direct3D 9.  No instala nada: cambia opciones del driver en vivo (C:\T500Mira\gpu.txt) mientras se juega.
$ErrorActionPreference = 'Continue'
$aqui = $PSScriptRoot; $sal = "$aqui\resultado.txt"; $juego = 'limbo'; $mira = 'C:\T500Mira'; $lista = "$mira\gpu.txt"; $reg = "$env:windir\T500Completa.log"
function Di($t) { Write-Host $t; Add-Content -Path $sal -Value $t -Encoding UTF8 }
Remove-Item "$aqui\resultado.*" -ErrorAction SilentlyContinue
Remove-Item "$env:windir\T500Gpu\captura.txt", $lista, "$mira\limbo*" -Force -ErrorAction SilentlyContinue
New-Item $mira -ItemType Directory -Force | Out-Null; icacls $mira /grant '*S-1-5-32-545:(OI)(CI)(M)' /q | Out-Null
Di "MEDIR, $(Get-Date -Format 'yyyy-MM-dd HH:mm')"
Write-Host ''; Write-Host 'Abre LIMBO, empieza la partida y deja al personaje QUIETO.' -ForegroundColor Green
Write-Host 'La medida empieza al minuto de abrirlo y dura unos 3 minutos.  Oiras tres pitidos al acabar: entonces cierra el juego.'
while (-not (Get-Process $juego -ErrorAction SilentlyContinue)) { Start-Sleep 1 }
$t0 = Get-Date; Start-Sleep 60
foreach ($o in '', 'sysmem', 'gmem', 'nolrz', 'noblit', 'nobin', '') {
    if (-not (Get-Process $juego -ErrorAction SilentlyContinue)) { Di 'EL JUEGO SE HA CERRADO'; break }
    if ($o) { Set-Content $lista $o -Encoding ASCII } else { Set-Content $lista 'nada' -Encoding ASCII }
    Di "$(Get-Date -Format 'HH:mm:ss') opcion: $(if ($o) { $o } else { 'como esta' })"; Start-Sleep 22
}
if (Get-Process $juego -ErrorAction SilentlyContinue) { Di "$(Get-Date -Format 'HH:mm:ss') traza"; Set-Content $lista 'traza' -Encoding ASCII; Start-Sleep 4; Set-Content $lista 'nada' -Encoding ASCII; Start-Sleep 2 }
Remove-Item $lista -Force -ErrorAction SilentlyContinue
Di "$(Get-Date -Format 'HH:mm:ss') fin"
1..3 | ForEach-Object { [console]::Beep(880, 400); Start-Sleep -Milliseconds 200 }
$n = 0; while ((Get-Process $juego -ErrorAction SilentlyContinue) -and $n++ -lt 300) { Start-Sleep 1 }
@(Get-Content $reg -Tail 9000 -ErrorAction SilentlyContinue | Where-Object { $_ -match 'limbo.*(ritmo|fall)|fluidez' } | Select-Object -Last 150) | Set-Content "$aqui\registro.txt"
$tmp = "$aqui\datos"; New-Item $tmp -ItemType Directory -Force | Out-Null; Copy-Item $sal, "$aqui\registro.txt" $tmp -Force
foreach ($a in Get-ChildItem $mira -File | Where-Object LastWriteTime -gt $t0) {      # otro programa puede tenerlos abiertos
    try { $f = [IO.File]::Open($a.FullName, 'Open', 'Read', 'ReadWrite, Delete'); $g = [IO.File]::Create("$tmp\$($a.Name)"); $f.CopyTo($g); $g.Close(); $f.Close() } catch { Write-Host "$($a.Name): $($_.Exception.Message)" }
}
Compress-Archive -Force -DestinationPath "$aqui\resultado.zip" -Path "$tmp\*"
Write-Host ''; Write-Host 'LISTO.  Mandame resultado.zip.' -ForegroundColor Green
