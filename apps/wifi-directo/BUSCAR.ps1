# Pide al driver del Wi-Fi que busque aparatos Wi-Fi Direct durante medio minuto y guarda lo que encuentra.  No instala nada ni reinicia.
$ErrorActionPreference = 'Continue'; $aqui = $PSScriptRoot; $log = "$env:windir\T500Wifi.log"; $par = 'HKLM:\SYSTEM\CurrentControlSet\Services\T500Wifi\Parameters'; $t = "$aqui\t"; $zip = "$aqui\directo.zip"
Remove-Item $t, $zip -Recurse -Force -ErrorAction SilentlyContinue; New-Item -ItemType Directory $t -Force | Out-Null
function Lineas($f) { try { $s = New-Object IO.FileStream $f, 'Open', 'Read', 'ReadWrite, Delete'; $r = New-Object IO.StreamReader $s; $l = $r.ReadToEnd() -split "`r?`n"; $r.Close(); $l } catch { @() } }
if (-not (Test-Path $par)) { Write-Host 'No encuentro el driver del Wi-Fi.' -ForegroundColor Red; exit }
Write-Host 'En la tele, abre la pantalla de Miracast (en JVC suele llamarse Wireless Display o Compartir pantalla) y dejala esperando.' -ForegroundColor Yellow
if (-not $env:T500_PRUEBA) { Read-Host 'Cuando la tele este esperando, pulsa Intro' | Out-Null }
$n0 = [Math]::Max(0, @(Lineas $log).Count - 1); $red0 = Test-Connection 1.1.1.1 -Count 2 -Quiet
Set-ItemProperty $par Directo 1 -Type DWord
Write-Host 'Buscando, unos 40 segundos...'; $t0 = Get-Date; $visto = 0; $fin = $false; $l = @()
while (-not $fin -and ((Get-Date) - $t0).TotalSeconds -lt 90) {
  Start-Sleep 1; $l = @(Lineas $log | Select-Object -Skip $n0 | Where-Object { $_ -match 'DIRECTO:' })
  for (; $visto -lt $l.Count; $visto++) { Write-Host "  $($l[$visto])" }
  $fin = [bool]($l -match 'DIRECTO: fin')
  if (-not $l -and ((Get-Date) - $t0).TotalSeconds -gt 20) { break }
}
$red1 = Test-Connection 1.1.1.1 -Count 3 -Quiet
Set-Content "$t\resultado.txt" (@("WI-FI DIRECT, $(Get-Date -Format 'yyyy-MM-dd HH:mm')", "internet antes $red0, despues $red1") + $l) -Encoding UTF8
Lineas $log | Select-Object -Last 1500 | Set-Content "$t\T500Wifi.log" -Encoding UTF8
Lineas "$env:windir\T500Dsp.log" | Select-Object -Last 200 | Set-Content "$t\T500Dsp.log" -Encoding UTF8
foreach ($d in 'T500Wifi', 'T500Dsp') { $k = Get-ItemProperty "HKLM:\SYSTEM\CurrentControlSet\Services\$d\Parameters"; Add-Content "$t\resultado.txt" "$d Hecho $($k.Hecho) Paso $($k.Paso) Fallos $($k.Fallos) Cortes $($k.Cortes)" }
Compress-Archive "$t\*" $zip -Force; Remove-Item $t -Recurse -Force
Write-Host ''
if (-not $l) { Write-Host 'El driver no contesta: puede que siga el antiguo.  Ejecuta INSTALAR.cmd, reinicia y espera a que termine.' -ForegroundColor Red; Set-ItemProperty $par Directo 0 -Type DWord }
elseif ($l -match 'MIRACAST: PANTALLA|MIRACAST: manda y recibe') { Write-Host 'HE VISTO UNA PANTALLA MIRACAST.' -ForegroundColor Green }
elseif ($fin) { Write-Host 'No se ha visto ninguna pantalla Miracast.' -ForegroundColor Yellow }
else { Write-Host 'La busqueda no ha terminado.' -ForegroundColor Yellow }
Write-Host "Internet: $(if ($red1) { 'sigue bien' } elseif ($red0) { 'SE HA CORTADO' } else { 'no habia' })"
Write-Host 'Mandame directo.zip, de esta misma carpeta.'
