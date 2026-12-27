# Deja la DLL que iba bien, mide que parte del sombreador cuesta mas y prueba LIMBO dibujando con menos puntos.  Sin reiniciar.
$ErrorActionPreference = 'Continue'
$aqui = $PSScriptRoot; $sal = "$aqui\resultado.txt"; $juego = 'limbo'; $reg = "$env:windir\T500Completa.log"
function Di($t) { Write-Host $t; Add-Content -Path $sal -Value $t -Encoding UTF8 }
Remove-Item "$aqui\resultado.*" -ErrorAction SilentlyContinue
Remove-Item "$env:windir\T500Gpu\captura.txt", 'C:\T500Mira\gpu.txt' -Force -ErrorAction SilentlyContinue
if (Get-Process $juego -ErrorAction SilentlyContinue) { Stop-Process -Name $juego -Force; Start-Sleep 3 }
Di "LIMBO 6, $(Get-Date -Format 'yyyy-MM-dd HH:mm')"
$dll = "$env:windir\SysWOW64\T500D3D.dll"; $h = (Get-FileHash "$aqui\SysWOW64\T500D3D.dll").Hash
if ((Get-FileHash $dll).Hash -ne $h) {
    Copy-Item "$aqui\SysWOW64\T500D3D.dll" "$dll.nuevo" -Force
    if ((Get-FileHash "$dll.nuevo" -ErrorAction SilentlyContinue).Hash -ne $h) { Write-Host 'No se ha podido copiar la DLL.  Dimelo.' -ForegroundColor Red; exit }
    Remove-Item "$dll.viejo*" -ErrorAction SilentlyContinue; $v = "$dll.viejo$(Get-Random)"; Move-Item $dll $v
    Move-Item "$dll.nuevo" $dll -Force; if (-not (Test-Path $dll)) { Move-Item $v $dll }
    icacls $dll /grant '*S-1-15-2-1:(RX)' '*S-1-15-2-2:(RX)' /q | Out-Null
}
Di "DLL de 32 bits: $(if ((Get-FileHash $dll).Hash -eq $h) { 'puesta la que iba bien' } else { 'SE QUEDA LA DE ANTES' })"
Write-Host 'Midiendo, menos de un minuto...'
$p = Start-Process "$aqui\T500Mide9-x86.exe" -WorkingDirectory $aqui -PassThru -NoNewWindow -RedirectStandardOutput "$aqui\s.txt" -RedirectStandardError "$aqui\e.txt"; $null = $p.Handle
$bien = $p.WaitForExit(90000); if (-not $bien) { $p.Kill() }; Start-Sleep 1
Add-Content $sal (@("==== medidas, $(if ($bien) { "salida $($p.ExitCode)" } else { 'NO ACABA' })") + @(Get-Content "$aqui\s.txt")) -Encoding UTF8
Remove-Item "$aqui\s.txt", "$aqui\e.txt" -Force -ErrorAction SilentlyContinue
$aj = "${env:ProgramFiles(x86)}\Steam\steamapps\common\Limbo\settings.txt"; $raya = '(?m)^(\s*backbufferheight\s*=\s*)\d+'
$t = if (Test-Path $aj) { [IO.File]::ReadAllText($aj) } else { '' }
if ($t -match $raya) {
    if (-not (Test-Path "$aj.original")) { Copy-Item $aj "$aj.original" }
    Write-Host ''; Write-Host 'A cuantos puntos quieres que dibuje LIMBO?  Se amplia solo a toda la pantalla.' -ForegroundColor Cyan
    $n = Read-Host '1 = 480 (el mas rapido), 2 = 576 (intermedio), 3 = 720 (como hasta ahora)'
    $alto = @{ '1' = 480; '2' = 576; '3' = 720 }[$n.Trim()]; if (-not $alto) { $alto = 576 }
    try { [IO.File]::WriteAllText($aj, [regex]::Replace($t, $raya, "`${1}$alto")) } catch { Di "no se puede cambiar: $($_.Exception.Message)" }
    Di "alto: $(([regex]::Match([IO.File]::ReadAllText($aj), $raya)).Value)"
} else { Di "NO ENCUENTRO backbufferheight en $aj" }
Write-Host ''; Write-Host 'Ahora abre LIMBO y juega un par de minutos.  Al terminar, cierralo.' -ForegroundColor Green
$t0 = Get-Date; while (-not (Get-Process $juego -ErrorAction SilentlyContinue)) { Start-Sleep 1; if (((Get-Date) - $t0).TotalMinutes -gt 15) { break } }
$t0 = Get-Date; while (Get-Process $juego -ErrorAction SilentlyContinue) { Start-Sleep 1 }
Di "LIMBO abierto $([int]((Get-Date) - $t0).TotalSeconds) s"
@(Get-Content $reg -Tail 3000 -ErrorAction SilentlyContinue | Where-Object { $_ -match 'ritmo|fluidez|1280x|1024x5|85[0-9]x4' } | Select-Object -Last 60) | Add-Content $sal -Encoding UTF8
@(Get-WinEvent -FilterHashtable @{ LogName = 'Application'; Id = 1000; StartTime = $t0 } -ErrorAction SilentlyContinue | ForEach-Object { "CIERRE: $($_.Message -replace '\s+', ' ')" }) | Add-Content $sal -Encoding UTF8
$r = Read-Host 'LIMBO: 1 = mas rapido y se ve bien, 2 = mas rapido pero se ve borroso, 3 = igual de lento, 4 = no abre.  Escribe el numero'
Di "respuesta: $r"
Write-Host ''; Write-Host 'LISTO.  Mandame resultado.txt.' -ForegroundColor Green
