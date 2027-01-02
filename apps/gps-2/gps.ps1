# Le pide la posicion a Windows, como cualquier programa, y dice de donde la ha sacado.  La posicion solo sale en pantalla: no va en el zip.
$t = "$PSScriptRoot\t"; $zip = "$PSScriptRoot\gps.zip"
Remove-Item $t, $zip -Recurse -Force -ErrorAction SilentlyContinue; New-Item -ItemType Directory $t -Force | Out-Null
function Di($x, $c = 'Gray') { Write-Host $x -ForegroundColor $c; Add-Content "$t\resultado.txt" $x -Encoding UTF8 }
function Acaba {
  Copy-Item "$env:SystemRoot\T500Gps.log" $t -ErrorAction SilentlyContinue
  Get-Content "$env:SystemRoot\T500Wifi.log" -ErrorAction SilentlyContinue | Where-Object { $_ -match 'GPS:|QRTR: servicio (2|16) |SE HA CAIDO|RADIO LISTA|======' } | Select-Object -Last 400 | Set-Content "$t\wifi-gps.log" -Encoding UTF8
  Compress-Archive "$t\*" $zip -Force; Remove-Item $t -Recurse -Force
  Write-Host ''; Write-Host 'LISTO.  Mandame gps.zip, de esta misma carpeta.' -ForegroundColor Green; exit
}
function Motivo($e) { while ($e.InnerException) { $e = $e.InnerException }; $e.Message.Trim() }
Di "GPS EN WINDOWS, $(Get-Date -Format 'yyyy-MM-dd HH:mm:ss')"
$d = @(Get-PnpDevice -ErrorAction SilentlyContinue | Where-Object { $_.HardwareID -contains 'ROOT\T500Gps' })
if (!$d.Count) { Di 'El dispositivo del GPS no esta: abre antes INSTALAR.cmd.' Red; if (!$env:T500_PRUEBA) { Acaba } }
foreach ($x in $d) { Di "dispositivo: $($x.Status) $($x.Problem)" }
Di "servicio de ubicacion: $((Get-Service lfsvc -ErrorAction SilentlyContinue).Status)"
foreach ($k in 'HKLM:', 'HKCU:') { foreach ($s in '', '\NonPackaged') { $v = (Get-ItemProperty "$k\SOFTWARE\Microsoft\Windows\CurrentVersion\CapabilityAccessManager\ConsentStore\location$s" -ErrorAction SilentlyContinue).Value; Di "permiso $k$s $v" } }
$bien = $false
try {
  Add-Type -AssemblyName System.Runtime.WindowsRuntime
  $null = [Windows.Devices.Geolocation.Geolocator, Windows.Devices.Geolocation, ContentType = WindowsRuntime]
  $null = [Windows.Devices.Geolocation.Geoposition, Windows.Devices.Geolocation, ContentType = WindowsRuntime]
  $null = [Windows.Devices.Geolocation.GeolocationAccessStatus, Windows.Devices.Geolocation, ContentType = WindowsRuntime]
  $m = [WindowsRuntimeSystemExtensions].GetMethods() | Where-Object { $_.Name -eq 'AsTask' -and $_.GetParameters().Count -eq 1 -and $_.GetParameters()[0].ParameterType.Name -eq 'IAsyncOperation`1' } | Select-Object -First 1
  function Espera($op, $tipo, $seg) { $k = $m.MakeGenericMethod($tipo).Invoke($null, @($op)); if (!$k.Wait($seg * 1000)) { throw "no contesta en $seg s" }; $k.Result }
  $p = Espera ([Windows.Devices.Geolocation.Geolocator]::RequestAccessAsync()) ([Windows.Devices.Geolocation.GeolocationAccessStatus]) 60
  Di "permiso para este programa: $p"
  if ("$p" -ne 'Allowed') {
    Di 'La ubicacion esta apagada.  En la ventana que se abre, activa "Servicios de ubicacion" y el permiso para aplicaciones de escritorio.  Despues abre esto otra vez.' Yellow
    if (!$env:T500_PRUEBA) { Start-Process 'ms-settings:privacy-location' }; Acaba
  }
  $g = [Windows.Devices.Geolocation.Geolocator]::new(); $g.DesiredAccuracyInMeters = 20
  for ($v = 1; $v -le 4 -and !$bien; $v++) {
    Write-Host ''; Write-Host "Intento $v de 4: pidiendo la posicion a Windows, hasta minuto y medio..."
    $r = [Diagnostics.Stopwatch]::StartNew()
    try {
      $q = Espera ($g.GetGeopositionAsync([TimeSpan]::Zero, [TimeSpan]::FromSeconds(90))) ([Windows.Devices.Geolocation.Geoposition]) 100
      $c = $q.Coordinate; $de = "$($c.PositionSource)"; $bien = $de -eq 'Satellite'
      $con = if ($bien) { "PDOP $($c.SatelliteData.PositionDilutionOfPrecision)" } else { '' }
      Di "intento $v`: $([int]$r.Elapsed.TotalSeconds) s, sale de: $de, error de $([int]$c.Accuracy) m $con" $(if ($bien) { 'Green' } else { 'Yellow' })
      $ci = [Globalization.CultureInfo]::InvariantCulture; $s = $c.Point.Position
      Write-Host "  $($s.Latitude.ToString('F6', $ci)), $($s.Longitude.ToString('F6', $ci))   (esto no va en el zip)" -ForegroundColor Cyan
    } catch { Di "intento $v`: $([int]$r.Elapsed.TotalSeconds) s, no: $(Motivo $_.Exception)" Yellow }
  }
} catch { Di "No se ha podido preguntar: $(Motivo $_.Exception)" Red }
if ($bien) { Di 'WINDOWS USA EL GPS' Green; Di "Acierta: $(Read-Host 'Es donde estas? (S/N)')" } else { Di 'Windows no ha usado el GPS.' Yellow }
Di "Donde estaba la tablet: $(Read-Host 'Donde estaba la tablet? (calle, ventana, dentro)')"
Acaba
