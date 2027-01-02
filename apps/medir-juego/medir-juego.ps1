# medir-juego.ps1 - apunta en que se va el tiempo de un juego de OpenGL (drivers/mesa-t500: t500_mide.c)
$ErrorActionPreference = 'Continue'
$aqui = $PSScriptRoot; $t = 'C:\T500Traza'; $sal = "$aqui\resultado.txt"
Remove-Item "$aqui\resultado*", "$aqui\cubos*" -Force -ErrorAction SilentlyContinue
function Di($x) { $l = '{0:HH:mm:ss} {1}' -f (Get-Date), $x; Write-Host $l; Add-Content $sal $l }
if (-not (Test-Path "$env:windir\System32\T500GL.dll")) { 'Instala antes completa-20.'; exit }
foreach ($d in 'System32', 'SysWOW64') {
    foreach ($f in Get-ChildItem "$aqui\$d\*.dll") {
        $dll = "$env:windir\$d\$($f.Name)"
        if ((Test-Path $dll) -and (Get-FileHash $dll).Hash -eq (Get-FileHash $f.FullName).Hash) { continue }
        Remove-Item "$dll.viejo*" -ErrorAction SilentlyContinue; Move-Item $dll "$dll.viejo$(Get-Random)" -ErrorAction SilentlyContinue
        Copy-Item $f.FullName $dll -Force
        if ((Get-Item $dll -ErrorAction SilentlyContinue).Length -ne $f.Length) { Di "No puedo copiar $($f.Name).  Cierra los juegos y Steam, y prueba otra vez."; exit }
    }
}
Di 'DLL puestas'
$env:T500_DICE = '1'
foreach ($a in 'arm64', 'x64') {
    $p = Start-Process "$aqui\programas\$a\T500CuboD3D.exe" -ArgumentList "/tarjeta /prueba cubos-$a.txt" -WorkingDirectory $aqui -PassThru -NoNewWindow -RedirectStandardError "$aqui\cubos-$a.err.txt"; $null = $p.Handle
    if (-not $p.WaitForExit(90000)) { $p.Kill(); Di "texturas $a : NO ACABA" } else { Di "texturas $a : $(Get-Content "$aqui\cubos-$a.txt" -ErrorAction SilentlyContinue | Select-Object -Last 1)" }
}
Remove-Item $t -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory $t -Force | Out-Null
icacls $t /grant '*S-1-1-0:(OI)(CI)F' | Out-Null
icacls $t /grant '*S-1-15-2-1:(OI)(CI)F' | Out-Null
Set-Content "$t\mide.txt" 'si'
Write-Host ''
Write-Host 'AHORA: abre el juego y juega MINUTO Y MEDIO en una partida (no en el menu).  Luego cierralo y vuelve aqui.' -ForegroundColor Green
Write-Host 'Ira cambiando de forma de dibujar cada 10 segundos: es normal que unas veces vaya mejor que otras.'
Write-Host 'Si el juego ya estaba abierto, cierralo y abrelo otra vez.'
Read-Host 'Cuando lo hayas cerrado, pulsa Intro'
$m = @(Get-ChildItem "$t\mide-*.txt")
Di "medidos: $($m.Count)"
foreach ($f in $m) { Di "$($f.Name): $($f.Length) bytes"; Get-Content $f.FullName | Where-Object { $_ -match '^====' } | ForEach-Object { Di "  $_" }; Copy-Item $f.FullName "$aqui\resultado-$($f.Name)" }
Get-WinEvent -FilterHashtable @{LogName = 'Application'; StartTime = (Get-Date).AddMinutes(-20); Level = 1, 2 } -ErrorAction SilentlyContinue | Select-Object -First 10 | ForEach-Object { Add-Content $sal ('{0:HH:mm:ss} {1}: {2}' -f $_.TimeCreated, $_.ProviderName, ($_.Message -replace '\s+', ' ')) }
Remove-Item $t -Recurse -Force -ErrorAction SilentlyContinue
Compress-Archive -Force -DestinationPath "$aqui\resultado.zip" -Path @(Get-ChildItem "$aqui\resultado*.txt", "$aqui\cubos*" | ForEach-Object FullName)
Write-Host 'LISTO.  Mandame resultado.zip.' -ForegroundColor Green
