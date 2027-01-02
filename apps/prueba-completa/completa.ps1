# completa.ps1 - prueba de T500Display como tarjeta entera (pantalla + Adreno), con vuelta atras sola.
param([switch]$Quitar, [switch]$Dejar, [switch]$Traza, [switch]$Fija, [switch]$Mira)
$ErrorActionPreference = 'Continue'
$id = 'ACPI\SMTA0007\0'
$par = 'HKLM:\SYSTEM\CurrentControlSet\Services\T500Display\Parameters'
$una = 'HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\RunOnce'
$sal = "$PSScriptRoot\resultado-completa.txt"
try { Add-Type -Name Sueno -Namespace T500 -MemberDefinition '[DllImport("kernel32.dll")] public static extern uint SetThreadExecutionState(uint f);'; [T500.Sueno]::SetThreadExecutionState([uint32]2147483651) | Out-Null } catch { }      # que no se duerma durante la prueba
function Di($t) { $l = '{0:HH:mm:ss} {1}' -f (Get-Date), $t; Write-Host $l; Add-Content $sal $l }
function Clase { "HKLM:\SYSTEM\CurrentControlSet\Control\Class\" + (Get-ItemProperty "HKLM:\SYSTEM\CurrentControlSet\Enum\$id").Driver }
function Estado { $d = Get-PnpDevice -InstanceId $id -ErrorAction SilentlyContinue; "$($d.Status) $($d.Problem)" }
function Reinicia { pnputil /disable-device "$id" | Out-Null; Start-Sleep 3; pnputil /enable-device "$id" | Out-Null; Start-Sleep 5 }
function Vuelve {
    Set-ItemProperty $par Completa 0 -Type DWord -ErrorAction SilentlyContinue
    $c = Clase
    Remove-ItemProperty $c UserModeDriverName, UserModeDriverNameWow, InstalledDisplayDrivers, OpenGLDriverName, OpenGLVersion, OpenGLFlags, OpenGLDriverNameWow, OpenGLVersionWow, OpenGLFlagsWow -ErrorAction SilentlyContinue
    Remove-ItemProperty $una T500Completa -ErrorAction SilentlyContinue
    Set-ItemProperty $par CompletaCortes 0 -Type DWord -ErrorAction SilentlyContinue
}
function Guarda {
    foreach ($f in 'T500Completa.log', 'T500Display.log', 'T500Gpu.log') { Add-Content $sal "---- $f"; if (Test-Path "$env:windir\$f") { Get-Content "$env:windir\$f" -Tail 1500 | Add-Content $sal } }
    Add-Content $sal '---- avisos de Windows'
    Get-WinEvent -FilterHashtable @{LogName = 'System', 'Application'; StartTime = (Get-Date).AddMinutes(-15); Level = 1, 2, 3 } -ErrorAction SilentlyContinue |
        Where-Object { $_.ProviderName -match 'Display|dxg|Application Error|Dwm|BugCheck|WER|PnP|Kernel-Power|Desktop Window' } | Select-Object -First 40 |
        ForEach-Object { '{0:HH:mm:ss} {1} {2}: {3}' -f $_.TimeCreated, $_.ProviderName, $_.Id, ($_.Message -replace '\s+', ' ') } | Add-Content $sal
    $v = Get-ChildItem C:\Windows\Minidump\*.dmp -ErrorAction SilentlyContinue | Where-Object LastWriteTime -gt (Get-Date).AddMinutes(-20)
    Remove-Item "$PSScriptRoot\resultado.zip", "$PSScriptRoot\dibujos" -Recurse -Force -ErrorAction SilentlyContinue
    if (Test-Path C:\T500Traza) { Copy-Item C:\T500Traza "$PSScriptRoot\dibujos" -Recurse; Di "dibujos apuntados: $(@(Get-ChildItem "$PSScriptRoot\dibujos").Count) archivos" }
    Compress-Archive -Force -DestinationPath "$PSScriptRoot\resultado.zip" -Path (@($sal) + @(Get-ChildItem "$PSScriptRoot\foto*.png", "$PSScriptRoot\cubos*.txt", "$PSScriptRoot\cubos*.png", "$PSScriptRoot\cubos3*.bmp", "$PSScriptRoot\cambia*.etl" -ErrorAction SilentlyContinue | ForEach-Object FullName) + @(Get-Item "$PSScriptRoot\dibujos" -ErrorAction SilentlyContinue | ForEach-Object FullName) + @($v | ForEach-Object FullName))
}
function Foto($n) {
    try { Add-Type -AssemblyName System.Drawing; $b = New-Object Drawing.Bitmap 2000, 1200; $g = [Drawing.Graphics]::FromImage($b); $g.CopyFromScreen(0, 0, 0, 0, $b.Size); $b.Save("$PSScriptRoot\foto$n.png"); $g.Dispose(); $b.Dispose() } catch { Di "foto $n : $_" }
}
function Lanza($n, $o, $s, $e = 'T500CuboD3D.exe') {
    $p = Start-Process "$PSScriptRoot\$e" -ArgumentList "$o /prueba $n.txt" -WorkingDirectory $PSScriptRoot -PassThru -NoNewWindow -RedirectStandardError "$PSScriptRoot\$n.err.txt"; $null = $p.Handle
    if (-not $p.WaitForExit($s * 1000)) { $p.Kill(); Di "$n : NO ACABA" } else { Di ('{0}: salida {1:X8}' -f $n, $p.ExitCode) }
    if (Test-Path "$PSScriptRoot\$n.txt") { Get-Content "$PSScriptRoot\$n.txt" | Add-Content $sal }
}

if ($Mira) {
    Remove-Item "$PSScriptRoot\foto*.png", "$PSScriptRoot\cubos*", $sal -ErrorAction SilentlyContinue
    Di "pantalla: $(Estado); Completa $((Get-ItemProperty $par).Completa), cortes $((Get-ItemProperty $par).CompletaCortes)"
    foreach ($g in Get-PnpDevice -Class System -PresentOnly -ErrorAction SilentlyContinue | Where-Object Service -eq 'T500Gpu') { Di "T500Gpu: $($g.InstanceId) $($g.Status) $($g.Problem), Start $((Get-ItemProperty HKLM:\SYSTEM\CurrentControlSet\Services\T500Gpu).Start)" }
    foreach ($p in Get-Process) { try { if ($p.Modules.ModuleName -match 'T500D3D|T500GL') { Di "usa la Adreno: $($p.ProcessName) $($p.Id)" } } catch { } }
    Lanza 'cubos-m' '/mueve 8' 25; Lanza 'cubos' '/adreno 3' 40; Lanza 'cubos-gl' '3' 40 'programas\arm64\T500Cubo.exe'; Foto 1; Guarda; 'LISTO.  Mandame resultado.zip.'; exit
}
if ($Quitar -and (Get-ItemProperty $par).Completa -eq 2) { 'La Adreno deja de llevar la pantalla, tambien al encender.' }
if ($Quitar) { Add-Content $sal ''; Di 'quitar'; $p = (Get-ItemProperty (Clase)).UserModeDriverName; Vuelve; if ($p -or -not ((Estado) -match '^OK')) { Reinicia }; Di "pantalla: $(Estado)"; Guarda; 'LISTO.  Si la prueba se corto, mandame resultado.zip.'; exit }

if ([Environment]::TickCount64 -lt 135000 -and [Environment]::TickCount -gt 0 -and [Environment]::TickCount -lt 135000) { $e = [int](135 - [Environment]::TickCount / 1000); "Recien encendida: espero $e s"; Start-Sleep $e }
if (-not (Test-Path "$env:windir\T500Gpu\a630_sqe.fw")) { 'Falta T500Gpu: instala antes gpu-8.'; exit }
'Guarda lo que tengas abierto y cierra los programas.'
if ($Fija) { 'Se instala la Adreno como tarjeta de pantalla.  La pantalla se apagara unas cuantas veces mientras se comprueba (un minuto y medio).  Al acabar, reinicia.' }
elseif ($Dejar) { 'La pantalla se apagara unos segundos y luego la llevara la Adreno, hasta que reinicies o ejecutes quitar-completa.cmd.' }
else { 'La pantalla se apagara unos segundos.  Durante algo mas de un minuto la llevara la Adreno, y despues vuelve sola la de siempre.' }
if ($Traza) { 'Esta prueba dura unos 5 minutos: la pantalla se apagara y volvera 9 veces.  Es normal.' }
'Si se queda negra, NO toques nada durante 3 minutos.  Si ni asi vuelve, manten pulsado el boton de encendido y enciendela otra vez.'
Read-Host 'Pulsa Intro para empezar'
Remove-Item "$PSScriptRoot\foto*.png", "$PSScriptRoot\cubos*", $sal, "$PSScriptRoot\resultado.zip" -ErrorAction SilentlyContinue
if (Test-Path C:\T500Traza\mide.txt) { Remove-Item C:\T500Traza -Recurse -Force -ErrorAction SilentlyContinue }      # de medir-juego
foreach ($c in Get-ChildItem "$PSScriptRoot\T500Gpu\*.cer", "$PSScriptRoot\T500Display\*.cer") { certutil -f -addstore Root $c.FullName | Out-Null; certutil -f -addstore TrustedPublisher $c.FullName | Out-Null }
foreach ($d in 'System32', 'SysWOW64') {      # primero las que llevan el codigo; T500D3D.dll y T500GL.dll, las ultimas (en System32 solo reparten entre ARM64 y x64)
    foreach ($f in Get-ChildItem "$PSScriptRoot\$d\*.dll" | Sort-Object { $_.Name -notmatch '_' }, Name) {
        $dll = "$env:windir\$d\$($f.Name)"
        if (Test-Path $dll) { Remove-Item "$dll.viejo*" -ErrorAction SilentlyContinue; Move-Item $dll "$dll.viejo$(Get-Random)" -ErrorAction SilentlyContinue }
        Copy-Item $f.FullName $dll -Force
        if ((Get-Item $dll -ErrorAction SilentlyContinue).Length -ne $f.Length) { "No puedo copiar $($d)\$($f.Name): reinicia y prueba otra vez."; exit }
    }
}
& "$PSScriptRoot\T500Instalar.exe" quitar ROOT\T500Dibujo | Out-Null
function Gpu { Get-PnpDevice -Class System -PresentOnly -ErrorAction SilentlyContinue | Where-Object { $_.Service -eq 'T500Gpu' -and $_.Status -eq 'OK' } | Select-Object -First 1 }
function GpuVersion { $g = Gpu; if ($g) { (Get-PnpDeviceProperty -InstanceId $g.InstanceId -KeyName DEVPKEY_Device_DriverVersion).Data } else { 'no esta' } }
$trae = [regex]::Match((Get-Content "$PSScriptRoot\T500Gpu\T500Gpu.inf" -Raw), 'DriverVer\s*=\s*[\d/]+\s*,\s*([\d.]+)').Groups[1].Value
Di "T500Gpu: puesto $(GpuVersion), aqui $trae"
if ((GpuVersion) -ne $trae) {
    & "$PSScriptRoot\T500Instalar.exe" quitar ROOT\T500Gpu | Out-Null
    & "$PSScriptRoot\T500Instalar.exe" instalar "$PSScriptRoot\T500Gpu\T500Gpu.inf" ROOT\T500Gpu | ForEach-Object { Di $_ }
    Start-Sleep 2
    Di "T500Gpu: puesto $(GpuVersion)"
}
if ((GpuVersion) -ne $trae) {
    Write-Host ''
    Write-Host 'HAY QUE REINICIAR: algun programa tenia cogida la GPU.  No se ha cambiado nada de la pantalla.' -ForegroundColor Yellow
    Write-Host 'Reinicia la tablet y ejecuta otra vez el mismo archivo.' -ForegroundColor Yellow
    exit
}
Remove-Item "$env:windir\T500Completa.log" -ErrorAction SilentlyContinue
Di 'T500Display nuevo, como siempre'
pnputil /add-driver "$PSScriptRoot\T500Display\T500Display.inf" /install | ForEach-Object { if ($_.Trim()) { Di $_.Trim() } }
Start-Sleep 6
Set-ItemProperty $par Arranque 2 -Type DWord
$e = Estado; Di "pantalla de siempre: $e"
if ($e -notmatch '^OK') { Guarda; 'El driver nuevo no ha arrancado ni como siempre.  Mandame resultado.zip.'; exit }

# a partir de aqui, si se reinicia, al entrar se quita solo
Set-ItemProperty $una T500Completa "cmd /c `"$PSScriptRoot\quitar-completa.cmd`""
$c = Clase
New-ItemProperty $c UserModeDriverName -PropertyType MultiString -Value '<>', 'T500D3D.dll', 'T500D3D.dll' -Force | Out-Null
New-ItemProperty $c UserModeDriverNameWow -PropertyType MultiString -Value '<>', 'T500D3D.dll', 'T500D3D.dll' -Force | Out-Null
foreach ($w in '', 'Wow') {     # el OpenGL de la tarjeta, para que lo encuentren todos los programas
    New-ItemProperty $c "OpenGLDriverName$w" -PropertyType MultiString -Value 'T500GL.dll' -Force | Out-Null
    New-ItemProperty $c "OpenGLVersion$w" -PropertyType DWord -Value 1 -Force | Out-Null
    New-ItemProperty $c "OpenGLFlags$w" -PropertyType DWord -Value 1 -Force | Out-Null
}
New-ItemProperty $c InstalledDisplayDrivers -PropertyType MultiString -Value 'T500D3D' -Force | Out-Null
Set-ItemProperty $par Completa 1 -Type DWord
if ($Traza) { New-Item -ItemType Directory C:\T500Traza -Force | Out-Null; Remove-Item C:\T500Traza\*.bmp, C:\T500Traza\traza.txt -ErrorAction SilentlyContinue; icacls C:\T500Traza /grant '*S-1-1-0:(OI)(CI)F' | Out-Null }
if ($Traza) {        # una foto con cada forma de trabajar de la GPU; la ultima vuelta apunta los dibujos
    $k = 0
    foreach ($o in 'normal', 'flush', 'inorder', 'sysmem', 'gmem', 'notile', 'noblit', 'dclear,ddraw') {
        $k++; Set-Content C:\T500Traza\opciones.txt $o -Encoding ASCII
        Set-ItemProperty $par Completa 1 -Type DWord
        Reinicia; Start-Sleep 5
        Di "forma $k : $o, $(Estado)"; Start-Sleep 1; Foto "-forma$k"
    }
    Remove-Item C:\T500Traza\opciones.txt; Set-Content C:\T500Traza\apunta.txt 'si'
    Set-ItemProperty $par Completa 1 -Type DWord
}
Di 'cambio a la tarjeta entera'
$etl = "$PSScriptRoot\traza.etl"
Remove-Item "$PSScriptRoot\traza*", "$PSScriptRoot\cambia.etl" -ErrorAction SilentlyContinue
logman start T500Traza -ets -p Microsoft-Windows-DxgKrnl 0xffffffffffffffff 3 -o $etl -bs 256 -nb 16 64 -max 30 -mode Circular | Out-Null
Reinicia
logman stop T500Traza -ets | Out-Null
Di "tarjeta entera: $(Estado)"
if ($Traza) { Start-Sleep 20 } else { Start-Sleep 12 }
Foto 1
$m = Get-Process dwm -ErrorAction SilentlyContinue
foreach ($p in Get-Process) { try { if ($p.Modules.ModuleName -match 'T500D3D|T500GL') { Di "usa la Adreno: $($p.ProcessName)" } } catch { } }
Di "dwm: $($m.Count) abiertos, desde $($m[0].StartTime)"
if (-not $Traza) {
    $env:T500_DICE = '1'
    Lanza 'cubos' '/adreno 3' 40
    Foto 2
    Lanza 'cubos2' '/compartir' 40
    Lanza 'cubos3' '/adreno /2d' 60
    logman start T500Cambia -ets -p Microsoft-Windows-DxgKrnl 0xffffffffffffffff 3 -o "$PSScriptRoot\cambia.etl" -bs 256 -nb 16 64 -max 30 -mode Circular | Out-Null
    Lanza 'cubos4' '/adreno /cambia' 90
    logman stop T500Cambia -ets | Out-Null
    Start-Sleep 3
    Foto 3
    foreach ($a in 'arm64', 'x64', 'x86') {     # sin copiar nada junto a los programas
        Lanza "cubos-gl-$a" '3' 60 "programas\$a\T500Cubo.exe"
        if ($a -ne 'arm64') { Lanza "cubos-d3d-$a" '/adreno 3' 60 "programas\$a\T500CuboD3D.exe"; Lanza "cubos-comp-$a" '/tarjeta' 90 "programas\$a\T500CuboD3D.exe" }
    }
}
if ($Fija) {         # medir como va y dejarla fija (sysmem, notile y las dos juntas van igual: medido el 24-dic)
    $op = "$env:windir\T500Gpu\opciones.txt"; $mejor = $null; $top = -1.0; $k = 0
    foreach ($o in , 'normal') {
        $k++; Set-Content $op $o -Encoding ASCII
        Set-ItemProperty $par Completa 1 -Type DWord
        Reinicia; Start-Sleep 6
        Remove-Item "$PSScriptRoot\cubos-m$k.txt" -ErrorAction SilentlyContinue
        $p = Start-Process "$PSScriptRoot\T500CuboD3D.exe" -ArgumentList "/prueba cubos-m$k.txt /mueve 8" -WorkingDirectory $PSScriptRoot -PassThru; $null = $p.Handle
        if (-not $p.WaitForExit(25000)) { $p.Kill() }
        $t = Get-Content "$PSScriptRoot\cubos-m$k.txt" -ErrorAction SilentlyContinue | Select-Object -Last 1
        Di "$o : $t"
        if ($t -match 'VENTANA: ([\d.]+)') { $v = [double]::Parse($Matches[1], [Globalization.CultureInfo]::InvariantCulture); if ($v -gt $top * 1.05) { $top = $v; $mejor = $o } }
    }
    if ($mejor -and $mejor -ne 'normal') { Set-Content $op $mejor -Encoding ASCII } else { Remove-Item $op -ErrorAction SilentlyContinue }
    Di "se queda: $mejor ($top imagenes por segundo)"
    if ((Estado) -match '^OK' -and $top -gt 0) {
        Remove-ItemProperty $una T500Completa -ErrorAction SilentlyContinue
        Set-ItemProperty $par CompletaCortes 0 -Type DWord
        Set-ItemProperty $par Completa 2 -Type DWord
        Di 'fija al encender'
        Guarda
        Write-Host 'INSTALADA.  Mandame resultado.zip y REINICIA la tablet: ya tiene que encender con la Adreno.' -ForegroundColor Green
        'Para quitarla: quitar-completa.cmd.'
    } else { Di 'algo no ha ido bien: no se deja fija'; Vuelve; Reinicia; Guarda; 'NO SE HA INSTALADO.  Mandame resultado.zip.' }
    exit
}
if ($Dejar) {
    Di 'se queda puesta'
    Guarda
    'LISTO.  La Adreno lleva la pantalla.  Usala con normalidad.'
    'Al acabar, ejecuta quitar-completa.cmd y mandame resultado.zip.  Si reinicias sin quitarla, se quita sola.'
    exit
}
Di 'vuelta a la de siempre'
Vuelve
Reinicia
Di "pantalla: $(Estado)"
Start-Sleep 4
try {
    tracerpt $etl -o "$PSScriptRoot\traza.csv" -of CSV -y | Out-Null
    Add-Content $sal '---- traza de Windows'
    $l = Get-Content "$PSScriptRoot\traza.csv" | Where-Object { $_ -match 'Error|Fail|0xC0|SetDisplayMode|CommitVidPn|VidPn' -and $_ -notmatch 'Rundown' }
    Add-Content $sal "lineas: $($l.Count)"
    $l | Select-Object -First 500 | ForEach-Object { $_ -replace '\s+', ' ' } | Add-Content $sal
} catch { Di "traza: $_" }
Guarda
$r = Read-Host 'Como se veia mientras tanto? (1 = bien, 2 = negra, 3 = rara o a trozos, 4 = no se)'
Di "se veia: $r"
Guarda
if ($Traza) { Remove-Item C:\T500Traza -Recurse -Force -ErrorAction SilentlyContinue }
'HECHO.  Mandame resultado.zip.'
