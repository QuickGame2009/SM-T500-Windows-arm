# Suelta la microSD para poder sacarla con la tablet encendida.  Solo toca la ranura; nunca el disco interno.
$disp = 'ACPI\QCOM24BF\1'
$d = Get-Disk | Where-Object { $_.BusType -eq 'SD' -and -not $_.IsBoot -and -not $_.IsSystem } | Select-Object -First 1
if (-not $d) { Write-Host 'No hay ninguna tarjeta puesta.'; exit 0 }
foreach ($l in (Get-Partition -DiskNumber $d.Number | Where-Object DriveLetter).DriveLetter) { Write-VolumeCache -DriveLetter $l -ErrorAction SilentlyContinue }
pnputil.exe /disable-device $disp | Out-Null
if ($LASTEXITCODE -eq 0) {
  Write-Host 'Ya puedes sacar la tarjeta.  Al volver a meter la bandeja aparecera sola.' -ForegroundColor Green
} else {
  if ($LASTEXITCODE -eq 3010) { pnputil.exe /enable-device $disp | Out-Null }
  Write-Host 'La tarjeta esta en uso: NO la saques.  Cierra lo que tengas abierto de ella y repitelo.' -ForegroundColor Red
}
