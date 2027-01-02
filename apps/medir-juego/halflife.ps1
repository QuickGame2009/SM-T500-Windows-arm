# halflife.ps1 - pone la DLL de OpenGL de 32 bits y mide Half-Life.  No reinicia.
$ErrorActionPreference = 'Continue'; $aqui = $PSScriptRoot; $dll = "$env:windir\SysWOW64\T500GL.dll"; $nueva = "$aqui\SysWOW64\T500GL.dll"
while (Get-Process hl, steam -ErrorAction SilentlyContinue) { Write-Host 'Cierra Half-Life y Steam del todo (icono de Steam junto al reloj, Salir) y pulsa Intro.' -ForegroundColor Yellow; Read-Host | Out-Null }
if ((Get-FileHash $dll -ErrorAction SilentlyContinue).Hash -ne (Get-FileHash $nueva).Hash) {
    Copy-Item $nueva "$dll.nuevo" -Force
    if ((Get-FileHash "$dll.nuevo" -ErrorAction SilentlyContinue).Hash -ne (Get-FileHash $nueva).Hash) { Write-Host 'NO SE HA COPIADO. Todo sigue como estaba.' -ForegroundColor Red; exit 1 }
    Remove-Item "$dll.viejo*" -ErrorAction SilentlyContinue; $v = "$dll.viejo$(Get-Random)"
    if (Test-Path $dll) { Move-Item $dll $v -ErrorAction SilentlyContinue }
    Move-Item "$dll.nuevo" $dll -Force -ErrorAction SilentlyContinue
    if (-not (Test-Path $dll)) { Move-Item $v $dll }
    icacls $dll /grant '*S-1-15-2-1:(RX)' '*S-1-15-2-2:(RX)' /q | Out-Null
}
if ((Get-FileHash $dll).Hash -ne (Get-FileHash $nueva).Hash) { Write-Host 'NO SE HA CAMBIADO: reinicia y abrelo otra vez.' -ForegroundColor Red; exit 1 }
Write-Host 'DLL puesta. Pruebo un momento con unos cubos...' -ForegroundColor Green
Remove-Item "$aqui\cubo*" -Force -ErrorAction SilentlyContinue
foreach ($m in 0, 1) {      # sin y con lo de antes
    if ($m) { $env:T500_FINISH = '1'; $env:T500_MUESTRAS = '1' }
    $p = Start-Process "$aqui\T500Cubo.exe" -ArgumentList "60 /suave /prueba cubo$m.txt" -WorkingDirectory $aqui -PassThru; if (-not $p.WaitForExit(60000)) { $p.Kill(); 'NO ACABA' }
    Get-Content "$aqui\cubo$m.txt" -ErrorAction SilentlyContinue
}
Remove-Item Env:T500_FINISH, Env:T500_MUESTRAS
& "$aqui\medir-solo.ps1"
Compress-Archive -Update -DestinationPath "$aqui\resultado.zip" -Path @(Get-ChildItem "$aqui\cubo*" | ForEach-Object FullName)
