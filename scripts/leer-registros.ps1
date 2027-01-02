# leer-registros.ps1 - con la tablet en TWRP, copia al PC los registros de la instalacion de Windows.  Lo abre LEER-REGISTROS.cmd.
# No borra ni formatea nada.
$ErrorActionPreference = 'Continue'
$kit = Split-Path -Parent $PSScriptRoot; $a = Join-Path $kit ("registros-{0:HHmm}" -f (Get-Date)); $l = Join-Path $kit 'letras-registros.txt'
New-Item -ItemType Directory -Force $a | Out-Null
function Disco { Get-Disk | Where-Object FriendlyName -like '*Linux File-Stor*' | Select-Object -First 1 }
try {
  if (-not (Disco)) { & (Join-Path $PSScriptRoot '03-massstorage.ps1') -Si }
  for ($i = 0; $i -lt 20 -and -not (Disco); $i++) { Start-Sleep 3 }
  if (-not (Disco)) { throw 'El PC no ve el disco de la tablet.  Esta en TWRP y con el cable puesto?' }
  Remove-Item $l -Force -ErrorAction SilentlyContinue
  & (Join-Path $PSScriptRoot 'montar-tablet.ps1') -Letras $l
  $w = (Get-Content $l -ErrorAction Stop).Trim().Split(' ')[0]; if ($w -notmatch '^[A-Z]$') { throw 'La particion de Windows no tiene letra.' }
  if (-not (Test-Path "${w}:\Windows\System32")) { throw "En ${w}: no esta Windows." }
  $que = "T500\*.log", "T500\drivers\*.txt", "Windows\T500*.log", "Windows\HimaxSpiTouch.log", "Windows\Panther\setupact.log", "Windows\Panther\setuperr.log", "Windows\Panther\UnattendGC\*.log",
    "Windows\System32\oobe\*.log", "Windows\INF\setupapi.dev.log", "Windows\Setup\State\State.ini", "Windows\System32\winevt\Logs\System.evtx", "Windows\System32\winevt\Logs\Application.evtx", "Windows\Minidump\*.dmp"
  foreach ($q in $que) { foreach ($f in @(Get-ChildItem "${w}:\$q" -Force -ErrorAction SilentlyContinue)) {
    $n = $f.FullName.Substring(3) -replace '\\', '__'; Copy-Item -LiteralPath $f.FullName (Join-Path $a $n) -Force -ErrorAction SilentlyContinue; Write-Host "  $n  $([int]($f.Length / 1KB)) KB" } }
  Get-ChildItem "${w}:\T500", "${w}:\T500\drivers", "${w}:\Windows\T500*", "${w}:\Windows\Setup\Scripts" -Force -ErrorAction SilentlyContinue | ForEach-Object { "{0:yyyy-MM-dd HH:mm:ss}  {1,12}  {2}" -f $_.LastWriteTime, $_.Length, $_.FullName } | Set-Content (Join-Path $a 'lista.txt') -Encoding UTF8
  $d = Disco; Write-VolumeCache -DriveLetter $w -ErrorAction SilentlyContinue; Start-Sleep 2; Set-Disk -Number $d.Number -IsOffline $true -ErrorAction SilentlyContinue
  Write-Host ''; Write-Host "LISTO.  Avisa: los registros estan en $(Split-Path -Leaf $a).  No reinicies la tablet todavia." -ForegroundColor Green
} catch { Write-Host ''; Write-Host "ERROR: $($_.Exception.Message)" -ForegroundColor Red }
[void](Read-Host 'Pulsa Intro para cerrar')
