# preparar-winre.ps1 - prepara el Entorno de recuperacion (WinRE) de la tablet para que sirva de algo:
#   - partmgr.sys y volmgr.sys parcheados (sin ellos WinRE arranca pero no ve el disco C:)
#   - driver del tactil (HimaxSpiTouch) y su firmware (el de la propia tablet)
# Se hace desde el PC con la tablet en modo disco (3-massstorage.cmd + 5-montar.cmd).  Despues, en la tablet,
# windows\activar-winre.cmd lo activa.
#
# Uso (PowerShell como administrador, o preparar-winre.cmd):
#   .\preparar-winre.ps1 -Windows K:
# Opciones: -Drivers carpeta (por defecto descomprime binarios\SM-T500-drivers-*.zip) | -Salida carpeta de trabajo
#           -Imagen carpeta: en vez de la tablet, la imagen montada por preparar-imagen (usa y deja su
#           Windows\System32\Recovery\Winre.wim; Windows la pone en su sitio al instalarse).
param(
    [string]$Windows = '',
    [string]$Imagen = '',
    [string]$Drivers = '',
    [string]$Salida = ''
)
$ErrorActionPreference = 'Stop'
$kit = Split-Path -Parent $PSScriptRoot
if (-not $Salida) { $Salida = Join-Path $kit 'winre' }
if ($Imagen) { $W = $Imagen.TrimEnd('\') }
elseif ($Windows) { $W = $Windows.TrimEnd('\', ':') + ':' }
else { throw 'Indica -Windows <letra de la tablet> o -Imagen <carpeta de la imagen montada>' }
$id = [Security.Principal.WindowsIdentity]::GetCurrent()
if (-not (New-Object Security.Principal.WindowsPrincipal($id)).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) { throw 'Ejecuta como administrador.' }
if (-not (Test-Path "$W\Windows\System32\config\SYSTEM")) { throw "En $W no esta Windows (pon la letra de la tablet en modo disco)" }
New-Item -ItemType Directory -Force $Salida | Out-Null
Start-Transcript -Path (Join-Path $Salida 'preparar-winre.log') -Force | Out-Null
$mnt = Join-Path $Salida 'montaje'; $tmp = Join-Path $Salida 'tmp'; $wim = Join-Path $Salida 'Winre.wim'
$montada = $false
function Paso($t) { Write-Host ''; Write-Host "== $t" -ForegroundColor Cyan }
try {
    Paso 'Imagen de WinRE de la tablet'
    $dst = if ($Imagen) { "$W\Windows\System32\Recovery\Winre.wim" } else { "$W\Recovery\WindowsRE\Winre.wim" }
    $src = @($dst, "$W\Windows\System32\Recovery\Winre.wim") | Where-Object { Test-Path $_ } | Select-Object -First 1
    if (-not $src) { throw "No encuentro Winre.wim ni en $W\Recovery\WindowsRE ni en $W\Windows\System32\Recovery" }
    Write-Host "Origen: $src"
    $orig = Join-Path $Salida 'Winre-original.wim'
    if ($Imagen) { Copy-Item $src $orig -Force }   # el de la imagen recien exportada es siempre el original
    elseif (-not (Test-Path $orig)) { Copy-Item $src $orig -Force; Write-Host "Copia de seguridad: $orig" }
    Copy-Item $orig $wim -Force
    attrib -r -h -s $wim
    $info = Get-WindowsImage -ImagePath $wim -Index 1
    Write-Host ("{0}, version {1}" -f $info.ImageName, $info.Version)

    Paso 'Drivers'
    if (-not $Drivers) {
        $zip = Get-ChildItem (Join-Path $kit 'binarios') -Filter 'SM-T500-drivers-*.zip' | Sort-Object Name | Select-Object -Last 1
        if (-not $zip) { throw 'No encuentro binarios\SM-T500-drivers-*.zip; indica la carpeta con -Drivers' }
        Remove-Item $tmp -Recurse -Force -ErrorAction SilentlyContinue
        Expand-Archive $zip.FullName $tmp -Force
        $Drivers = Join-Path $tmp 'drivers'
    }
    $fw = "$W\Windows\System32\drivers\Himax_firmware_lide_hsd.bin"
    if (-not (Test-Path $fw)) { Write-Host "AVISO: no hay $fw; WinRE no tendra tactil" -ForegroundColor Yellow; $fw = $null }

    Paso 'Montando'
    if (Test-Path $mnt) { & dism.exe /Unmount-Image /MountDir:$mnt /Discard | Out-Null; Remove-Item $mnt -Recurse -Force -ErrorAction SilentlyContinue }
    New-Item -ItemType Directory -Force $mnt | Out-Null
    Mount-WindowsImage -ImagePath $wim -Index 1 -Path $mnt | Out-Null
    $montada = $true

    Paso 'partmgr.sys y volmgr.sys'
    $global:LASTEXITCODE = 0
    & (Join-Path $PSScriptRoot 'parchear-sistema.ps1') -Windows (Join-Path $mnt 'Windows')
    if ($LASTEXITCODE -eq 1) {
        Write-Host 'AVISO: la version de WinRE no es una de las conocidas; se sigue sin parchear (WinRE no vera C:)' -ForegroundColor Yellow
    }

    Paso 'Tactil'
    Add-WindowsDriver -Path $mnt -Driver (Join-Path $Drivers 'HimaxSpiTouch') -Recurse -ForceUnsigned | ForEach-Object { Write-Host "  $($_.OriginalFileName)" }
    if ($fw) { Copy-Item $fw (Join-Path $mnt 'Windows\System32\drivers\Himax_firmware_lide_hsd.bin') -Force; Write-Host 'Firmware copiado' }
    # El tactil es un HID virtual (VHF): necesita vhf.sys y su servicio, que WinRE (WinPE) puede no traer.
    $drvRE = Join-Path $mnt 'Windows\System32\drivers'
    foreach ($f in 'vhf.sys', 'hidclass.sys', 'hidparse.sys', 'mshidkmdf.sys') {
        if (Test-Path (Join-Path $drvRE $f)) { Write-Host "  $f ya estaba en WinRE" }
        elseif (Test-Path "$W\Windows\System32\drivers\$f") { Copy-Item "$W\Windows\System32\drivers\$f" $drvRE -Force; Write-Host "  $f copiado de la tablet" -ForegroundColor Yellow }
        else { Write-Host "  AVISO: falta $f" -ForegroundColor Yellow }
    }
    # El dispositivo HID que crea VHF (HID_DEVICE_SYSTEM_VHF) lo instala hidvhf.inf, pero ese INF incluye
    # MsHidKmdf.inf, que WinRE no trae (y una copia a mano no vale: solo admite INF del sistema), asi que falla
    # (e0000219) y el tactil no aparece.  Se anade T500VhfRE.inf (lo mismo sin Include) y se quita hidvhf.inf
    # de DriverDatabase\DeviceIds\HID_DEVICE_SYSTEM_VHF para que Windows elija el nuestro.
    Add-WindowsDriver -Path $mnt -Driver (Join-Path $PSScriptRoot 'winre\T500VhfRE.inf') -ForceUnsigned | ForEach-Object { Write-Host "  T500VhfRE.inf anadido como $($_.Driver)" }
    $eap = $ErrorActionPreference; $ErrorActionPreference = 'Continue'   # reg/takeown escriben en stderr si no hay nada que quitar
    & reg.exe load HKLM\T500RED (Join-Path $mnt 'Windows\System32\config\DRIVERS') | Out-Null
    try {
        # Todas las claves de DeviceIds con el hwid del HID virtual (reg.exe: el proveedor de PowerShell no las veia)
        $claves = & reg.exe query 'HKLM\T500RED\DriverDatabase\DeviceIds' /f 'HID_DEVICE_SYSTEM_VHF' /k 2>$null | Where-Object { $_ -like 'HKEY*' }
        if (-not $claves) { Write-Host '  AVISO: no encuentro HID_DEVICE_SYSTEM_VHF en DriverDatabase\DeviceIds' -ForegroundColor Yellow }
        foreach ($c in $claves) {
            Write-Host "  $c"
            & reg.exe query $c | Where-Object { $_ -match 'REG_' } | ForEach-Object { Write-Host "     $_" }
            & reg.exe delete $c /v hidvhf.inf /f 2>$null | Out-Null
            if ($LASTEXITCODE -eq 0) { Write-Host '     quitado hidvhf.inf' -ForegroundColor Yellow }
        }
        # El paquete de hidvhf tambien figura en DriverPackages y DriverInfFiles: se quita para que Windows ni lo
        # considere (si no, lo elige, falla porque ya no esta y solo despues pasa al nuestro).
        $pk = & reg.exe query 'HKLM\T500RED\DriverDatabase\DriverPackages' /f 'hidvhf.inf_' /k 2>$null | Where-Object { $_ -like 'HKEY*' }
        foreach ($c in @($pk) + @('HKLM\T500RED\DriverDatabase\DriverInfFiles\hidvhf.inf')) {
            if (-not $c) { continue }
            & cmd.exe /c "reg delete `"$c`" /f >nul 2>&1"
            if ($LASTEXITCODE -eq 0) { Write-Host "  quitado del registro de drivers: $($c -replace '^.*DriverDatabase\\','')" -ForegroundColor Yellow }
        }
    } finally { [gc]::Collect(); Start-Sleep 1; & reg.exe unload HKLM\T500RED | Out-Null }
    # Y el paquete de hidvhf de WinRE, para que no se pueda elegir aunque siga en alguna lista
    foreach ($x in @(Get-ChildItem (Join-Path $mnt 'Windows\System32\DriverStore\FileRepository') -Directory -Filter 'hidvhf.inf_*') + @(Get-ChildItem (Join-Path $mnt 'Windows\INF') -File -Filter 'hidvhf.*')) {
        # takeown /d acepta "s" o "y" segun el idioma de Windows: se prueban las dos sin mostrar errores
        if ($x.PSIsContainer) { & cmd.exe /c "takeown /f `"$($x.FullName)`" /a /r /d s >nul 2>&1 & takeown /f `"$($x.FullName)`" /a /r /d y >nul 2>&1" }
        else { & cmd.exe /c "takeown /f `"$($x.FullName)`" /a >nul 2>&1" }
        & cmd.exe /c "icacls `"$($x.FullName)`" /grant *S-1-5-32-544:F /t /c /q >nul 2>&1"
        Remove-Item $x.FullName -Recurse -Force -ErrorAction SilentlyContinue
        if (Test-Path $x.FullName) { & cmd.exe /c "rd /s /q `"$($x.FullName)`" 2>nul & del /f /q `"$($x.FullName)`" 2>nul" }
        if (Test-Path $x.FullName) { throw "No se pudo borrar $($x.FullName) de WinRE" }
        Write-Host "  borrado de WinRE: $($x.Name)" -ForegroundColor Yellow
    }
    $ErrorActionPreference = $eap
    & reg.exe load HKLM\T500RE (Join-Path $mnt 'Windows\System32\config\SYSTEM') | Out-Null
    try {
        foreach ($sv in @(@('vhf', 'vhf.sys'), @('mshidkmdf', 'mshidkmdf.sys'))) {
            $k = "HKLM\T500RE\ControlSet001\Services\$($sv[0])"
            if (-not (Get-ItemProperty "Registry::$($k -replace '^HKLM','HKEY_LOCAL_MACHINE')" -Name ImagePath -ErrorAction SilentlyContinue)) {
                & reg.exe add $k /v Type /t REG_DWORD /d 1 /f | Out-Null
                & reg.exe add $k /v Start /t REG_DWORD /d 3 /f | Out-Null
                & reg.exe add $k /v ErrorControl /t REG_DWORD /d 1 /f | Out-Null
                & reg.exe add $k /v ImagePath /t REG_EXPAND_SZ /d "System32\drivers\$($sv[1])" /f | Out-Null
                Write-Host "  Servicio $($sv[0]) creado en WinRE" -ForegroundColor Yellow
            } else { Write-Host "  Servicio $($sv[0]) ya estaba" }
        }
        # Orientacion y resolucion de la pantalla como en Windows (Configuracion > Pantalla): se copia
        # GraphicsDrivers\Configuration y \Connectivity del Windows de la tablet.
        $eap2 = $ErrorActionPreference; $ErrorActionPreference = 'Continue'
        & reg.exe load HKLM\T500W "$W\Windows\System32\config\SYSTEM" | Out-Null
        try {
            $cs = '{0:D3}' -f (Get-ItemProperty 'Registry::HKEY_LOCAL_MACHINE\T500W\Select').Current
            foreach ($sub in 'Configuration', 'Connectivity') {
                $o = "HKLM\T500W\ControlSet$cs\Control\GraphicsDrivers\$sub"
                & reg.exe query $o 2>$null | Out-Null
                if ($LASTEXITCODE -eq 0) {
                    & reg.exe copy $o "HKLM\T500RE\ControlSet001\Control\GraphicsDrivers\$sub" /s /f | Out-Null
                    Write-Host "  pantalla: $sub copiado de Windows (orientacion como en la tablet)"
                }
            }
        } finally { [gc]::Collect(); Start-Sleep 1; & reg.exe unload HKLM\T500W | Out-Null; $ErrorActionPreference = $eap2 }
        # Como en Windows: USB en modo host (Synopsys URS) y log del tactil para diagnosticar
        & reg.exe add 'HKLM\T500RE\ControlSet001\Control\USB' /v OsDefaultRoleSwitchMode /t REG_DWORD /d 1 /f | Out-Null
        & reg.exe add 'HKLM\T500RE\ControlSet001\Services\HimaxSpiTouch\Parameters' /v Log /t REG_DWORD /d 0 /f | Out-Null
        Write-Host '  USB en modo host (OsDefaultRoleSwitchMode=1)'
    } finally { [gc]::Collect(); & reg.exe unload HKLM\T500RE | Out-Null }

    Paso 'Inicio de WinRE (tactil y USB en caliente)'
    # t500-inicio.cmd se ejecuta al arrancar WinRE: instala el HID virtual del tactil y quita la suspension
    # selectiva del USB.  Si existe C:\T500\winre-diag, copia ahi los logs (para diagnosticar).
    $ini = Join-Path $mnt 'Windows\System32\winpeshl.ini'
    Copy-Item (Join-Path $PSScriptRoot 'winre\t500-inicio.cmd') (Join-Path $mnt 'Windows\System32\t500-inicio.cmd') -Force
    if (-not (Test-Path $ini)) { throw 'WinRE no tiene winpeshl.ini' }
    $t = Get-Content $ini -Raw
    $m = [regex]::Match($t, '(?im)^\s*AppPath\s*=\s*(.+?)\s*$')
    $re = if ($m.Success) { $m.Groups[1].Value } else { 'X:\sources\recovery\recenv.exe' }
    if ($re -match 't500') { $re = 'X:\sources\recovery\recenv.exe' }
    $t = "[LaunchApps]`r`nX:\Windows\System32\cmd.exe, /c start `"`" /b X:\Windows\System32\t500-inicio.cmd`r`n$re`r`n"
    Set-Content $ini $t -Encoding Ascii
    if ((Get-Content $ini -Raw) -notmatch 't500-inicio') { throw 'No se pudo modificar winpeshl.ini' }
    Write-Host 'winpeshl.ini: t500-inicio.cmd y despues recenv.exe'

    Paso 'Guardando'
    Dismount-WindowsImage -Path $mnt -Save | Out-Null
    $montada = $false
    Export-WindowsImage -SourceImagePath $wim -SourceIndex 1 -DestinationImagePath "$wim.nuevo" -CompressionType max | Out-Null
    Move-Item "$wim.nuevo" $wim -Force

    Paso $(if ($Imagen) { 'Copiando a la imagen' } else { 'Copiando a la tablet' })
    New-Item -ItemType Directory -Force (Split-Path $dst) | Out-Null
    if (Test-Path $dst) {
        & takeown.exe /f $dst /a | Out-Null; & icacls.exe $dst /grant '*S-1-5-32-544:F' | Out-Null   # en la imagen es de TrustedInstaller
        attrib -r -h -s $dst
    }
    Copy-Item $wim $dst -Force
    attrib +h +s $dst
    Remove-Item $mnt, $tmp -Recurse -Force -ErrorAction SilentlyContinue
    Write-Host ''
    Write-Host "LISTO: $dst" -ForegroundColor Green
    if (-not $Imagen) { Write-Host 'Ahora, en la tablet (CMD de administrador): C:\T500\activar-winre.cmd  (o windows\activar-winre.cmd del kit)' }
} catch {
    Write-Host "ERROR: $($_.Exception.Message)" -ForegroundColor Red
    if ($montada) { Dismount-WindowsImage -Path $mnt -Discard -ErrorAction SilentlyContinue | Out-Null }
    Stop-Transcript | Out-Null
    exit 1
}
Stop-Transcript | Out-Null
