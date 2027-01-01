# Prueba sin radio que forma de ofrecer Wi-Fi Direct acepta Windows, y deja puesta la primera que vale.  Lo llama instalar-wifi.ps1, con $par, Di, Acaba y Aparato ya hechos.
# El driver lee Ensayo al cargarse y lo borra: si desaparece, es que se ha vuelto a cargar.  Asi, pase lo que pase, al reiniciar arranca de verdad.
$nota = Join-Path (Split-Path (Split-Path $aqui)) 'ensayo.txt'; $vale = 0; $roto = $false
"ENSAYO $(Get-Date -Format 'yyyy-MM-dd HH:mm')" | Set-Content $nota -Encoding UTF8
foreach ($n in 'Directa', 'DirectaVa', 'Variante') { Set-ItemProperty $par $n 0 -Type DWord }
function Recarga {
  $id = (Aparato T500Wifi).InstanceId; if (-not $id) { return $false }
  Start-Process pnputil.exe -ArgumentList "/restart-device `"$id`"" -WindowStyle Hidden | Out-Null
  for ($i = 0; $i -lt 90; $i++) { if (-not (Get-ItemProperty $par -ErrorAction SilentlyContinue).Ensayo) { return $true }; Start-Sleep -Milliseconds 500 }
  return $false
}
function Mira($v) {          # hasta 20 s; si Windows sigue adelante se nota enseguida
  $r = 0
  for ($i = 0; $i -lt 40; $i++) { Start-Sleep -Milliseconds 500; $r = [int](Get-ItemProperty $par -ErrorAction SilentlyContinue).EnsayoVisto; if ((($r -shr 16) -band 0xFF) -and ($v -eq 0 -or ($r -band 0x40000000))) { break } }
  $x = "  variante $v`: pieza $(if ($r -band 0x40000000) { 'SI' } else { 'no' }), tarjeta $(if ($r -band 0x20000000) { 'SI' } else { 'no' }), $($r -band 0xFFFF) ordenes, $(($r -shr 16) -band 0xFF) busquedas"
  Di $x; Add-Content $nota $x -Encoding UTF8; return $r
}
Write-Host 'Probando formas de ofrecer Wi-Fi Direct: de uno a tres minutos, sin Wi-Fi mientras.  No cierres la ventana.' -ForegroundColor Yellow
for ($i = 0; $i -lt 60 -and (Get-ItemProperty $par).Ensayo; $i++) { Start-Sleep -Milliseconds 500 }
if ((Get-ItemProperty $par).Ensayo) { $roto = -not (Recarga) }
if (-not $roto) {
  Mira 0 | Out-Null
  foreach ($v in 1..5) {
    Set-ItemProperty $par Ensayo ($v + 1) -Type DWord
    if (-not (Recarga)) { $roto = $true; Add-Content $nota "  variante $v`: Windows no vuelve a cargar el driver" -Encoding UTF8; break }
    $r = Mira $v; if (($r -band 0x40000000) -and (($r -shr 16) -band 0xFF)) { $vale = $v; break }
  }
}
Set-ItemProperty $par Ensayo 0 -Type DWord
if ($vale) { Set-ItemProperty $par Variante $vale -Type DWord; Set-ItemProperty $par Directa 1 -Type DWord }
Add-Content $nota "vale: $vale" -Encoding UTF8
Copy-Item $log (Join-Path (Split-Path $nota) 'ensayo.log') -Force -ErrorAction SilentlyContinue
if ($vale) { Write-Host "Windows acepta la variante $vale.  Ahora se enciende el Wi-Fi de verdad." -ForegroundColor Green } else { Write-Host 'Ninguna vale: se deja el Wi-Fi normal, sin Wi-Fi Direct.' -ForegroundColor Yellow }
if (-not $roto) {             # Hecho distinto de 0 y de vacio solo lo pone el arranque de verdad
  Remove-ItemProperty $par Hecho -ErrorAction SilentlyContinue
  $id = (Aparato T500Wifi).InstanceId; $p = Start-Process pnputil.exe -ArgumentList "/restart-device `"$id`"" -WindowStyle Hidden -PassThru
  if (-not $p.WaitForExit(45000)) { $roto = $true }
}
if ($roto) { Acaba 'Hay que REINICIAR la tablet otra vez para que vuelva el Wi-Fi.  Lo probado ya esta guardado.' Yellow 0 }
