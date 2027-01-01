# Los programas de 32 bits no usaban la GPU: en una instalacion nueva faltaba decirle a Windows cual es su DLL de Direct3D.  Lo pone y lo comprueba.
$ErrorActionPreference = 'Continue'; $aqui = $PSScriptRoot; Set-Location $aqui; $sal = "$aqui\resultado.txt"; Remove-Item $sal, "$aqui\x86.*" -ErrorAction SilentlyContinue
function Di($x, $c = 'Gray') { Write-Host $x -ForegroundColor $c; Add-Content $sal $x -Encoding UTF8 }
function Mira {
    Remove-Item "$aqui\x86.*" -ErrorAction SilentlyContinue; $env:T500_DICE = '1'
    $q = Start-Process "$aqui\cubo-x86.exe" -ArgumentList '/tarjeta /prueba x86.txt' -WorkingDirectory $aqui -PassThru -RedirectStandardError "$aqui\x86.err"; $null = $q.Handle
    if (-not $q.WaitForExit(90000)) { $q.Kill(); Di '  la prueba no acaba' }
    $l = @(Get-Content "$aqui\x86.txt", "$aqui\x86.err" -ErrorAction SilentlyContinue); $l | ForEach-Object { Add-Content $sal "    $_" -Encoding UTF8 }; [bool]($l -cmatch '^DIRECT3D EN LA ADRENO: nivel')
}
Di "PROGRAMAS DE 32 BITS, $(Get-Date -Format 'yyyy-MM-dd HH:mm')"
$c = Get-ChildItem 'HKLM:\SYSTEM\CurrentControlSet\Control\Class\{4d36e968-e325-11ce-bfc1-08002be10318}' -ErrorAction SilentlyContinue | Where-Object { $_.GetValue('DriverDesc') -eq 'Pantalla SM-T500' } | Select-Object -First 1
if (-not $c) { Di 'No encuentro la tarjeta (Pantalla SM-T500).' Red; exit }
if (-not (Test-Path "$env:windir\SysWOW64\T500D3D.dll")) { Di 'Falta la DLL de 32 bits (SysWOW64\T500D3D.dll).' Red; exit }
Di "Antes: $($c.GetValue('UserModeDriverNameWow') -join ', ')"
if (Mira) { Di 'Los programas de 32 bits ya usan la GPU: no hacia falta.' Green; exit }
New-ItemProperty $c.PSPath UserModeDriverNameWow -PropertyType MultiString -Value 'T500D3D.dll', 'T500D3D.dll', 'T500D3D.dll' -Force | Out-Null
if (@((Get-Item $c.PSPath).GetValue('UserModeDriverNameWow')).Count -ne 3) { Di 'No se ha podido cambiar.  Mandame resultado.txt' Red; exit }
Di 'Puesto.  Comprobando...'
if (Mira) { Di 'ARREGLADO: los programas de 32 bits ya usan la GPU.  No hace falta reiniciar.' Green; exit }
Di 'PUESTO, pero Windows no lo coge hasta reiniciar.  Despues de reiniciar, abre esto otra vez para comprobarlo.' Yellow
if ((Read-Host 'Cierra lo que tengas abierto.  Reinicio ahora? (S/N)') -match '^\s*s') { shutdown /r /t 3 }
