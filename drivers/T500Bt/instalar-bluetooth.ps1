# Saca de la propia tablet los dos ficheros de firmware del Bluetooth (particion bluetooth de Android; del disco solo se lee).
# Lo llama instalar.cmd T500Bt.  Son de Qualcomm: no se publican.
param([string]$Disco = '', [string]$Destino = "$env:windir\T500Bt")
$ErrorActionPreference = 'Stop'
. (Join-Path (Split-Path $PSScriptRoot) 'android.ps1')
$que = 'apbtfw11.tlv', 'apnv11.bin'
function Faltan($a) { @($que | Where-Object { -not (Test-Path (Join-Path $a $_)) -or (Get-Item (Join-Path $a $_)).Length -lt 1000 }).Count }
if (-not (Faltan $Destino)) { Write-Host '  el firmware del Bluetooth ya estaba'; exit 0 }
$tmp = Join-Path ([IO.Path]::GetTempPath()) 't500bt'
try {
  $discos = if ($Disco) { @($Disco) } else { @(Get-Disk | Sort-Object Number | ForEach-Object { "\\.\PhysicalDrive$($_.Number)" }) }
  $bt = $null
  foreach ($x in $discos) {
    try { $script:base = [long]0; $script:fs = Abre $x; $bt = Busca-Parte 'bluetooth' } catch { }
    if ($bt) { break }
    if ($script:fs) { $script:fs.Dispose(); $script:fs = $null }
  }
  if (-not $bt) { throw 'no encuentro la particion bluetooth de Android' }
  if (Test-Path $tmp) { Remove-Item $tmp -Recurse -Force }; New-Item -ItemType Directory $tmp -Force | Out-Null
  $script:base = $bt; Abre-Fat; Fat-Recorre (Read-At $script:dir0 ($script:fatRaiz * 32)) $tmp 'image' '^(apbtfw11\.tlv|apnv11\.bin)$'
  if (Faltan $tmp) { throw 'la particion no tiene los ficheros' }
  New-Item -ItemType Directory $Destino -Force | Out-Null
  foreach ($f in $que) { Copy-Item (Join-Path $tmp $f) $Destino -Force }
  Write-Host "  firmware del Bluetooth sacado de la tablet: $([int]($script:bFat / 1KB)) KB"
} catch { Write-Host "  AVISO: sin el firmware el Bluetooth no funcionara: $($_.Exception.Message)" -ForegroundColor Yellow; exit 1 }
finally { if ($script:fs) { $script:fs.Dispose() }; Remove-Item $tmp -Recurse -Force -ErrorAction SilentlyContinue }
