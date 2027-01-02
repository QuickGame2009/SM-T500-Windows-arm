# corregir-imagen.ps1 - mete en imagen\install.wim, ya preparada, los scripts de instalacion de esta carpeta, sin volver a prepararla.
# Lo abre CORREGIR-IMAGEN.cmd.  No toca la tablet.
$ErrorActionPreference = 'Stop'; $ProgressPreference = 'SilentlyContinue'
$kit = Split-Path -Parent $PSScriptRoot; $wim = Join-Path $kit 'imagen\install.wim'; $m = Join-Path $kit 'imagen\montaje'; $sal = Join-Path $kit 'corregir-imagen.log'; $puesta = $false
function Di([string]$T, [string]$C = 'Gray') { Write-Host $T -ForegroundColor $C; Add-Content $sal $T -Encoding UTF8 }
Set-Content $sal "CORREGIR LA IMAGEN, $(Get-Date -Format 'yyyy-MM-dd HH:mm')" -Encoding UTF8
try {
  if (-not (Test-Path $wim)) { throw 'No hay imagen\install.wim: pulsa antes Preparar en INSTALADOR.cmd.' }
  if (Test-Path $m) { & dism.exe /English /Unmount-Image "/MountDir:$m" /Discard | Out-Null; & dism.exe /English /Cleanup-Mountpoints | Out-Null; Remove-Item $m -Recurse -Force -ErrorAction SilentlyContinue }
  New-Item -ItemType Directory -Force $m | Out-Null
  Di 'Abriendo la imagen (unos minutos)...'; Mount-WindowsImage -ImagePath $wim -Index 1 -Path $m | Out-Null; $puesta = $true
  $w = Join-Path $kit 'windows'; $sc = Join-Path $m 'Windows\Setup\Scripts\SetupComplete.cmd'
  if (-not (Test-Path "$m\T500\drivers")) { throw 'Esta imagen no la ha hecho el kit nuevo.' }
  Copy-Item "$w\SetupComplete.cmd" $sc -Force
  foreach ($n in 'instalar-antes.ps1', 'terminar-drivers.cmd', 'primer-inicio.cmd', 'activar-winre.cmd') { Copy-Item "$w\$n" "$m\T500\" -Force }
  # los scripts de los drivers, del paquete mas reciente (los .sys no se tocan)
  $zip = Get-ChildItem "$kit\binarios\SM-T500-drivers-*.zip" | Sort-Object Name | Select-Object -Last 1; if (-not $zip) { throw 'Falta binarios\SM-T500-drivers-*.zip' }
  Add-Type -AssemblyName System.IO.Compression.FileSystem; $z = [IO.Compression.ZipFile]::OpenRead($zip.FullName); $cu = 0
  try { foreach ($e in $z.Entries) {
    $n = $e.FullName -replace '\\', '/'; if ($n -notmatch '^drivers/(.+\.(ps1|cmd))$') { continue }
    $a = Join-Path "$m\T500\drivers" ($Matches[1] -replace '/', '\'); if (-not (Test-Path (Split-Path $a))) { continue }
    [IO.Compression.ZipFileExtensions]::ExtractToFile($e, $a, $true); $cu++ } } finally { $z.Dispose() }
  if ($cu -lt 6 -or -not (Select-String -Path "$m\T500\drivers\android.ps1" -SimpleMatch 'fatRaiz' -Quiet)) { throw "Los scripts de los drivers no se han puesto bien ($cu)" }
  Di "Scripts de los drivers: $cu, de $($zip.Name)"
  Set-Content "$m\T500\fecha.txt" ([DateTime]::UtcNow.ToString("yyyy-MM-dd'T'HH:mm:ss'Z'")) -Encoding ASCII
  foreach ($n in 'instalar-antes.ps1', 'terminar-drivers.cmd') { if ((Get-FileHash "$w\$n").Hash -ne (Get-FileHash "$m\T500\$n").Hash) { throw "No se ha copiado $n" } }
  if ((Get-FileHash "$w\SetupComplete.cmd").Hash -ne (Get-FileHash $sc).Hash) { throw 'No se ha copiado SetupComplete.cmd' }
  Di 'Guardando la imagen (unos minutos)...'; Dismount-WindowsImage -Path $m -Save | Out-Null; $puesta = $false
  Remove-Item $m -Recurse -Force -ErrorAction SilentlyContinue
  $v = Get-WindowsImage -ImagePath $wim -Index 1; Di "BIEN: imagen corregida ($($v.Version)).  Ya puedes pulsar 2. Instalar Windows." Green
} catch {
  Di "ERROR: $($_.Exception.Message)" Red
  if ($puesta) { try { Dismount-WindowsImage -Path $m -Discard | Out-Null; Di 'La imagen se queda como estaba.' } catch { } }
}
[void](Read-Host 'Pulsa Intro para cerrar')
