# Guarda lo pendiente y suelta la microSD para poder sacarla.  Nunca toca el disco del sistema.
$d = Get-Disk | Where-Object { $_.BusType -eq 'SD' -and -not $_.IsBoot -and -not $_.IsSystem } | Select-Object -First 1
if (-not $d) { Write-Host 'No hay ninguna tarjeta puesta.'; exit 0 }
foreach ($l in (Get-Partition -DiskNumber $d.Number | Where-Object DriveLetter).DriveLetter) {
  try { Write-VolumeCache -DriveLetter $l -ErrorAction Stop } catch { Write-Host "No se pudo guardar ${l}: NO saques la tarjeta. $($_.Exception.Message)" -ForegroundColor Red; exit 1 }
  fsutil.exe volume dismount "${l}:" | Out-Null
  if ($LASTEXITCODE) { Write-Host "No se pudo soltar ${l}: NO saques la tarjeta." -ForegroundColor Red; exit 1 }
}
Write-Host 'Ya puedes sacar la tarjeta.' -ForegroundColor Green
