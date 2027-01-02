# Prueba del GPS, fase 1.  Le pide al driver (T500Wifi, Parameters\Gps) que busque satelites hasta 10 minutos y ensena lo que pasa.
# La posicion exacta solo sale en pantalla: no se guarda en el zip, y al acabar se borra del registro.
param([int]$Segundos = 600)
$par = 'HKLM:\SYSTEM\CurrentControlSet\Services\T500Wifi\Parameters'; $log = "$env:SystemRoot\T500Wifi.log"; $t = "$PSScriptRoot\t"; $zip = "$PSScriptRoot\gps.zip"
Remove-Item $t, $zip -Recurse -Force -ErrorAction SilentlyContinue; New-Item -ItemType Directory $t -Force | Out-Null
function Di($x, $c = 'Gray') { Write-Host $x -ForegroundColor $c; Add-Content "$t\resultado.txt" $x -Encoding UTF8 }
function Lee { $p = Get-ItemProperty $par -ErrorAction SilentlyContinue; $o = @{}; foreach ($n in 'Estado', 'Vistos', 'Sats', 'Fuerza', 'Lat', 'Lon', 'Duda', 'Usados', 'Segundos') { $v = $p."Gps$n"; $o[$n] = if ($null -eq $v) { 0 } else { [BitConverter]::ToInt32([BitConverter]::GetBytes([uint32]([int64]$v -band 0xFFFFFFFFL)), 0) } }; $o }
function Borra { foreach ($n in 'Lat', 'Lon') { Remove-ItemProperty $par "Gps$n" -ErrorAction SilentlyContinue } }
Di "PRUEBA DEL GPS, $(Get-Date -Format 'yyyy-MM-dd HH:mm:ss')"
Di "Hecho $((Get-ItemProperty $par).Hecho), driver $((Get-Item "$env:SystemRoot\System32\drivers\T500Wifi.sys" -ErrorAction SilentlyContinue).LastWriteTime)"
Borra; Set-ItemProperty $par GpsEstado 0 -Type DWord; Set-ItemProperty $par Gps $Segundos -Type DWord
Write-Host ''
Write-Host 'Pon la tablet al aire libre o pegada a una ventana, con cielo a la vista.  Puede tardar varios minutos.'
Write-Host ''
$r = [Diagnostics.Stopwatch]::StartNew(); $arranca = $false; $fijo = 0
while ($r.Elapsed.TotalSeconds -lt $Segundos + 20) {
  Start-Sleep 2; $g = Lee; $s = [int]$r.Elapsed.TotalSeconds
  if ($g.Estado) { $arranca = $true }
  if (!$arranca) { if ($s -gt 25) { Di 'El driver no ha empezado la prueba: falta instalarlo, o el Wi-Fi no esta en marcha.' Red; break }; continue }
  if ($g.Estado -in 3, 4, 8, 9) { break }
  $linea = "  {0,4} s   satelites: {1,2} vistos, {2,2} seguidos, el mejor a {3} dB" -f $s, $g.Vistos, $g.Sats, $g.Fuerza
  if ($g.Estado -eq 2) { if (!$fijo) { $fijo = $s }; $linea += "   HAY POSICION (error de unos $($g.Duda) m)" }
  Write-Host ("`r" + $linea.PadRight(110)) -NoNewline
  if ($s % 20 -lt 2) { Add-Content "$t\resultado.txt" $linea -Encoding UTF8 }
  if ($fijo -and $s - $fijo -gt 40) { break }
}
$g = Lee; Write-Host ''; Write-Host ''
if ($g.Segundos -gt 0) {
  Di "HAY POSICION: a los $($g.Segundos) s, con $($g.Usados) satelites y un error de unos $($g.Duda) m" Green
  $ci = [Globalization.CultureInfo]::InvariantCulture; $la = ($g.Lat / 1e7).ToString('F6', $ci); $lo = ($g.Lon / 1e7).ToString('F6', $ci)
  Write-Host "  $la, $lo" -ForegroundColor Cyan
  Write-Host '  (esto no se guarda en el zip: copialo en un mapa y mira si es donde estas)'
  Di "Acierta: $(Read-Host 'Es donde estas? (S/N)')"
} else { Di "SIN POSICION.  Estado $($g.Estado), $($g.Vistos) satelites vistos, $($g.Sats) seguidos, el mejor a $($g.Fuerza) dB" Yellow }
Di "Donde estaba la tablet: $(Read-Host 'Donde estaba la tablet? (calle, terraza, ventana, dentro)')"
if ((Lee).Estado -in 1, 2) {      # parar el receptor, y borrar la posicion cuando ya no se escriba mas
  Write-Host 'Apagando el GPS...'; Set-ItemProperty $par Gps 1 -Type DWord
  for ($i = 0; $i -lt 30 -and (Lee).Estado -in 1, 2; $i++) { Start-Sleep 1 }
  Start-Sleep 1
}
Borra
Get-Content $log -ErrorAction SilentlyContinue | Where-Object { $_ -match 'GPS:|QRTR: servicio (2|16) |SE HA CAIDO|RADIO LISTA|======' } | Select-Object -Last 600 | Set-Content "$t\gps.log" -Encoding UTF8
Compress-Archive "$t\*" $zip -Force; Remove-Item $t -Recurse -Force
Write-Host ''; Write-Host 'LISTO.  Mandame gps.zip, de esta misma carpeta.' -ForegroundColor Green
