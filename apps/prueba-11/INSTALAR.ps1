# Pone las DLL de Direct3D de esta carpeta en Windows.  -Volver: las que habia antes.
param([switch]$Volver)
$ErrorActionPreference = 'Continue'; $aqui = $PSScriptRoot; $sal = "$aqui\instalar.txt"; $guarda = "$env:windir\T500Gpu\d3d-anterior"
function Di($t) { Write-Host $t; Add-Content $sal $t -Encoding UTF8 }
function Fin($t, $c) { Di $t; Write-Host 'Pulsa Intro para cerrar' -ForegroundColor $c; Read-Host | Out-Null; exit }
Set-Content $sal "$(if ($Volver) { 'VOLVER' } else { 'INSTALAR' }), $(Get-Date -Format 'yyyy-MM-dd HH:mm')" -Encoding UTF8
$de = if ($Volver) { $guarda } else { "$aqui\windows" }
$l = @(foreach ($f in 'System32\T500D3D_arm64.dll', 'System32\T500D3D_x64.dll', 'SysWOW64\T500D3D.dll') { [pscustomobject]@{ De = "$de\$f"; A = "$env:windir\$f"; Copia = "$guarda\$f" } })
foreach ($x in $l) { if (-not (Test-Path $x.De)) { Fin "Falta $($x.De): no se ha cambiado nada." Yellow }; if (-not (Test-Path $x.A)) { Fin "En Windows no esta $($x.A): instala antes la grafica (instalar.cmd T500Display)." Yellow } }
if (-not $Volver -and -not (Test-Path $guarda)) {
    foreach ($x in $l) { New-Item -ItemType Directory (Split-Path $x.Copia) -Force | Out-Null; Copy-Item $x.A $x.Copia -Force; if ((Get-FileHash $x.A).Hash -ne (Get-FileHash $x.Copia -ErrorAction SilentlyContinue).Hash) { Remove-Item $guarda -Recurse -Force; Fin 'No se ha podido guardar la de antes: no se ha cambiado nada.' Yellow } }
    Di 'Guardadas las de antes.'
}
$mal = 0
foreach ($x in $l) {
    $h = (Get-FileHash $x.De).Hash; $n = $x.A.Substring($env:windir.Length + 1)
    if ((Get-FileHash $x.A).Hash -eq $h) { Di "$n`: ya estaba"; continue }
    Copy-Item $x.De "$($x.A).nuevo" -Force -ErrorAction SilentlyContinue
    if ((Get-FileHash "$($x.A).nuevo" -ErrorAction SilentlyContinue).Hash -ne $h) { Di "$n`: NO SE HA COPIADO: $($Error[0])"; $mal++; continue }
    Remove-Item "$($x.A).viejo*" -ErrorAction SilentlyContinue; $v = "$($x.A).viejo$(Get-Random)"       # en uso no se puede borrar, pero si cambiar de nombre
    Move-Item $x.A $v -ErrorAction SilentlyContinue; Move-Item "$($x.A).nuevo" $x.A -Force -ErrorAction SilentlyContinue
    if (-not (Test-Path $x.A)) { Move-Item $v $x.A }
    icacls $x.A /grant '*S-1-15-2-1:(RX)' '*S-1-15-2-2:(RX)' /q | Out-Null
    if ((Get-FileHash $x.A).Hash -eq $h) { Di "$n`: puesta" } else { Di "$n`: SE QUEDA LA DE ANTES"; $mal++ }
}
if ($mal) { Fin 'No reinicies: mandame instalar.txt' Red }
Di 'PUESTO.  Guarda lo que tengas abierto.'
Write-Host 'Pulsa Intro para reiniciar.' -ForegroundColor Green; Read-Host | Out-Null; if (-not $env:T500_PRUEBA) { shutdown /r /t 3 }
