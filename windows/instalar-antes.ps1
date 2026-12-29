# instalar-antes.ps1 - lo llama SetupComplete.cmd.  Pone el reloj en hora e instala los drivers con un tiempo maximo para cada uno.
#   -SoloHora   solo el reloj
# El reloj: la tablet no guarda la fecha y sin Internet empieza en la de la UEFI.  Si es anterior a los certificados de los drivers,
# Windows no da por buena la firma y pregunta en una ventana que durante la instalacion no se ve: se quedaba en "Un momento..." (29-dic).
param([switch]$SoloHora)
$ErrorActionPreference = 'Continue'
$d = @(); $f = Join-Path $PSScriptRoot 'fecha.txt'
if (Test-Path $f) { try { $d += [DateTime]::ParseExact((Get-Content $f -TotalCount 1).Trim(), "yyyy-MM-dd'T'HH:mm:ss'Z'", [Globalization.CultureInfo]::InvariantCulture, 'AssumeUniversal,AdjustToUniversal') } catch { "fecha.txt: $($_.Exception.Message)" } }
foreach ($c in Get-ChildItem "$PSScriptRoot\*.cer", "$PSScriptRoot\drivers\*\*.cer" -ErrorAction SilentlyContinue) { try { $d += (New-Object Security.Cryptography.X509Certificates.X509Certificate2 $c.FullName).NotBefore.ToUniversalTime().AddHours(1) } catch { } }
$min = $d | Sort-Object | Select-Object -Last 1; $ya = [DateTime]::UtcNow
if ($min -and $ya -lt $min) { Set-Date $min.ToLocalTime() | Out-Null; "Reloj: de $($ya.ToString('yyyy-MM-dd HH:mm')) a $([DateTime]::UtcNow.ToString('yyyy-MM-dd HH:mm')) UTC" } else { "Reloj bien: $($ya.ToString('yyyy-MM-dd HH:mm')) UTC" }
if ($SoloHora) { exit 0 }
$env:T500_CALLADO = '1'
foreach ($x in @('T500Bt', 4), @('T500Dsp', 7), @('T500Wifi', 8), @('T500Display', 10)) {
  $t = [Diagnostics.Stopwatch]::StartNew(); $log = Join-Path $PSScriptRoot "drivers-$($x[0]).log"
  $p = Start-Process cmd.exe "/d /c `"`"$PSScriptRoot\drivers\instalar.cmd`" $($x[0]) > `"$log`" 2>&1`"" -WindowStyle Hidden -PassThru; $null = $p.Handle
  $bien = $p.WaitForExit($x[1] * 60000)
  if (-not $bien) { & taskkill.exe /T /F /PID $p.Id 2>&1 | Out-Null }       # se reintenta al entrar en Windows (terminar-drivers.cmd)
  "$(Get-Date -Format 'HH:mm:ss')  $($x[0]): $(if ($bien) { 'terminado' } else { 'CORTADO, no acababa' }) a los $([int]$t.Elapsed.TotalSeconds) s"
  Get-Content $log -ErrorAction SilentlyContinue
}
exit 0
