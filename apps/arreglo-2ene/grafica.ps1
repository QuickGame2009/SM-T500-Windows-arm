# Solo los dos drivers de la grafica que hablan con TrustZone: T500Gpu y T500Venus.  La pantalla y las DLL no se tocan.
$raiz = "$PSScriptRoot\drivers"; $env:T500_SIN_PAUSA = '1'
. "$raiz\android.ps1"
foreach ($d in 'T500Gpu', 'T500Venus') {
  if (Mismo-Driver $d "$raiz\$d\$d.sys") { Write-Host "$d`: ya estaba"; continue }
  foreach ($c in Get-ChildItem "$raiz\$d\*.cer") { certutil -f -addstore Root $c.FullName | Out-Null; certutil -f -addstore TrustedPublisher $c.FullName | Out-Null }
  Instala-Driver $d "$raiz\$d\$d.inf" "$raiz\T500Instalar.exe" | ForEach-Object { Write-Host "  $d`: $_" }
  if ($LASTEXITCODE) { Write-Host "$d NO se ha instalado ($LASTEXITCODE)." -ForegroundColor Red } else { Write-Host "$d instalado." -ForegroundColor Green }
}
