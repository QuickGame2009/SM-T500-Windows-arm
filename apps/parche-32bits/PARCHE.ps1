# Parche para la v2026.12.31: los programas de 32 bits no usaban la GPU.  Le dice a Windows cual es su DLL de Direct3D y lo comprueba.
# Patch for v2026.12.31: 32-bit programs were not using the GPU.  It tells Windows which Direct3D DLL they use, then checks it.
$ErrorActionPreference = 'Continue'; $aqui = $PSScriptRoot; Set-Location $aqui; $sal = "$aqui\resultado.txt"; Remove-Item $sal -ErrorAction SilentlyContinue
function Di($es, $en, $c = 'Gray') { Write-Host $es -ForegroundColor $c; Write-Host $en -ForegroundColor $c; Add-Content $sal "$es`r`n$en" -Encoding UTF8 }
function Mira {
    Remove-Item "$aqui\x86.*" -ErrorAction SilentlyContinue
    $q = Start-Process "$aqui\prueba-x86.exe" -ArgumentList '/tarjeta /prueba x86.txt' -WorkingDirectory $aqui -PassThru; $null = $q.Handle
    if (-not $q.WaitForExit(90000)) { $q.Kill(); Di '  la prueba no acaba' '  the test does not finish' }
    $l = @(Get-Content "$aqui\x86.txt" -ErrorAction SilentlyContinue); $l | ForEach-Object { Add-Content $sal "    $_" -Encoding UTF8 }; Remove-Item "$aqui\x86.*" -ErrorAction SilentlyContinue
    [bool]($l -cmatch '^DIRECT3D EN LA ADRENO: nivel')
}
Di "Parche de 32 bits, $(Get-Date -Format 'yyyy-MM-dd HH:mm')" '32-bit patch'
$c = Get-ChildItem 'HKLM:\SYSTEM\CurrentControlSet\Control\Class\{4d36e968-e325-11ce-bfc1-08002be10318}' -ErrorAction SilentlyContinue | Where-Object { $_.GetValue('DriverDesc') -eq 'Pantalla SM-T500' } | Select-Object -First 1
if (-not $c) { Di 'No encuentro la grafica (Pantalla SM-T500): instala antes los drivers.' 'Graphics driver not found (Pantalla SM-T500): install the drivers first.' Red; exit }
if (-not (Test-Path "$env:windir\SysWOW64\T500D3D.dll")) { Di 'Falta SysWOW64\T500D3D.dll: instala antes los drivers.' 'SysWOW64\T500D3D.dll is missing: install the drivers first.' Red; exit }
if (@($c.GetValue('UserModeDriverNameWow')) -join ',' -ne 'T500D3D.dll,T500D3D.dll,T500D3D.dll') {
    New-ItemProperty $c.PSPath UserModeDriverNameWow -PropertyType MultiString -Value 'T500D3D.dll', 'T500D3D.dll', 'T500D3D.dll' -Force | Out-Null
    if (@((Get-Item $c.PSPath).GetValue('UserModeDriverNameWow')).Count -ne 3) { Di 'No se ha podido cambiar.' 'Could not change it.' Red; exit }
    Di 'Puesto.  Comprobando...' 'Applied.  Checking...'
} else { Di 'Ya estaba puesto.  Comprobando...' 'Already applied.  Checking...' }
if (Mira) { Di 'LISTO: los programas de 32 bits usan la GPU.' 'DONE: 32-bit programs use the GPU.' Green; exit }
Di 'Falta reiniciar.  Despues, abre esto otra vez para comprobarlo.' 'A restart is needed.  Then open this again to check it.' Yellow
if ((Read-Host 'Reiniciar ahora? / Restart now? (S/N, Y/N)') -match '^\s*[sy]') { shutdown /r /t 3 }
