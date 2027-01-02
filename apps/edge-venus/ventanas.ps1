# Arrastrar ventanas con video.  Primer doble clic: mide como va ahora, pone T500Gpu y T500Display y reinicia.  Segundo: mide otra vez.
$ErrorActionPreference = 'Continue'
$aqui = $PSScriptRoot; $sal = "$aqui\resultado.txt"; $perfil = "$env:TEMP\t500-edge"; $marca = "$env:windir\T500Gpu\instalado-ventanas.txt"
function Di($t) { Write-Host $t; Add-Content -Path $sal -Value $t -Encoding UTF8 }
$todos = 'T500Gpu', 'T500Display'
function Trae($d) { [regex]::Match((Get-Content "$aqui\$d\$d.inf" -Raw), 'DriverVer\s*=\s*[\d/]+\s*,\s*([\d.]+)').Groups[1].Value }
function Puesto($d) { $v = Get-PnpDevice -PresentOnly -ErrorAction SilentlyContinue | Where-Object Service -eq $d | Select-Object -First 1; if ($v) { "$((Get-PnpDeviceProperty -InstanceId $v.InstanceId -KeyName DEVPKEY_Device_DriverVersion).Data) $($v.Status)" } else { 'no esta' } }
$arranque = (Get-CimInstance Win32_OperatingSystem).LastBootUpTime.ToString('yyyyMMddHHmmss'); $este = ($todos | ForEach-Object { (Get-FileHash "$aqui\$_\$_.sys").Hash.Substring(0, 12) }) -join ' '
$m = @(Get-Content $marca -ErrorAction SilentlyContinue); $segunda = $m.Count -ge 2 -and $m[0] -eq $este
if ($segunda -and $m[1] -eq $arranque) { Write-Host 'Falta reiniciar. Guarda lo que tengas abierto y pulsa Intro para reiniciar.' -ForegroundColor Yellow; Read-Host | Out-Null; shutdown /r /t 3; exit }
$dib = "$env:windir\T500Completa.log"
function Suelto($que, $titulo, $dedo) {
    Di ''; Di "==== $que"
    $p = Start-Process "$aqui\T500CuboD3D.exe" -ArgumentList "/arrastra `"$titulo`" 6 $dedo" -WorkingDirectory $aqui -PassThru -NoNewWindow -RedirectStandardOutput "$aqui\mueve.txt"; [void]$p.WaitForExit(30000)
    Get-Content "$aqui\mueve.txt" -ErrorAction SilentlyContinue | ForEach-Object { Di "  $_" }
}
function Mide($cuando) {
    Di ''; Di "######## $cuando"; foreach ($d in $todos) { Di "$d $(Puesto $d)" }
    $antes = @(Get-Content $dib -ErrorAction SilentlyContinue).Count
    Start-Process notepad; Start-Sleep 3; Suelto 'Bloc de notas, con el dedo' 'Bloc de notas' 'dedo'; Get-Process notepad -ErrorAction SilentlyContinue | Where-Object { $_.StartTime -gt (Get-Date).AddSeconds(-40) } | Stop-Process -Force -ErrorAction SilentlyContinue
    if ($edge) {
        $script:normal = $true
        $script:mueve = '/arrastra "Edge y Venus" 6 dedo'; Prueba 'Edge con VP9, arrastrado con el dedo' 'vp9.webm' @()
        $script:mueve = '/arrastra "Edge y Venus" 6'; Prueba 'Edge con VP9, arrastrado con el raton' 'vp9.webm' @()
        if ($script:completa) { $script:mueve = '/arrastra "Edge y Venus" 6 dedo'; $script:otra = 'v.pause()'; Prueba 'Edge con el video en pausa, con el dedo' 'vp9.webm' @(); $script:otra = $null }
    }
    Di ''; Di "==== $dib"; Get-Content $dib -ErrorAction SilentlyContinue | Select-Object -Skip $antes | Where-Object { $_ -match 'fluidez|sin memoria|Venus:' } | Select-Object -First 60 | ForEach-Object { Di "  $_" }
}
. "$aqui\edge.ps1"
$edge = "${env:ProgramFiles(x86)}\Microsoft\Edge\Application\msedge.exe", "$env:ProgramFiles\Microsoft\Edge\Application\msedge.exe" | Where-Object { Test-Path $_ } | Select-Object -First 1
icacls $aqui /grant '*S-1-15-2-1:(OI)(CI)RX' '*S-1-15-2-2:(OI)(CI)RX' /q | Out-Null
Write-Host 'No toques la pantalla: las ventanas se mueven solas.' -ForegroundColor Yellow
if (-not $segunda) {
    Remove-Item "$aqui\foto*.jpg", "$aqui\resultado.zip" -ErrorAction SilentlyContinue
    Set-Content -Path $sal -Value "Ventanas, $(Get-Date -Format 'yyyy-MM-dd HH:mm')" -Encoding UTF8
    Di '==== lo ultimo que apunto la pantalla'; Get-Content $dib -ErrorAction SilentlyContinue | Where-Object { $_ -match 'fluidez' } | Select-Object -Last 40 | ForEach-Object { Di "  $_" }
    Mide 'ANTES'
    Di ''; Di '######## INSTALAR'
    $c = 'HKLM:\SYSTEM\CurrentControlSet\Control\Class\' + (Get-ItemProperty 'HKLM:\SYSTEM\CurrentControlSet\Enum\ACPI\SMTA0007\0').Driver; $par = 'HKLM:\SYSTEM\CurrentControlSet\Services\T500Display\Parameters'
    $nom = 'UserModeDriverName', 'UserModeDriverNameWow', 'InstalledDisplayDrivers', 'OpenGLDriverName', 'OpenGLVersion', 'OpenGLFlags', 'OpenGLDriverNameWow', 'OpenGLVersionWow', 'OpenGLFlagsWow'; $val = @{}
    foreach ($n in $nom) { $val[$n] = (Get-ItemProperty $c).$n }; $com = (Get-ItemProperty $par).Completa; $arr = (Get-ItemProperty $par).Arranque
    Di "tarjeta entera: $com, arranque $arr, $($val.UserModeDriverName -join ' ')"
    foreach ($d in $todos) {
        Di "$d ($(Puesto $d) -> $(Trae $d))"
        foreach ($f in Get-ChildItem "$aqui\$d\*.cer") { certutil -f -addstore Root $f.FullName | Out-Null; certutil -f -addstore TrustedPublisher $f.FullName | Out-Null }
        pnputil /add-driver "$aqui\$d\$d.inf" /install | Where-Object { $_.Trim() } | ForEach-Object { Di "  $_" }
        if ($LASTEXITCODE -notin 0, 259, 3010, 1641) { Di "  FALLO $LASTEXITCODE. No reinicies: mandame resultado.txt"; exit 1 }
    }
    Start-Sleep 4
    # que Windows no haya quitado lo de la tarjeta entera
    $c = 'HKLM:\SYSTEM\CurrentControlSet\Control\Class\' + (Get-ItemProperty 'HKLM:\SYSTEM\CurrentControlSet\Enum\ACPI\SMTA0007\0').Driver
    foreach ($n in $nom) { if ($null -ne $val[$n] -and $null -eq (Get-ItemProperty $c).$n) { New-ItemProperty $c $n -PropertyType $(if ($val[$n] -is [int]) { 'DWord' } else { 'MultiString' }) -Value $val[$n] -Force | Out-Null; Di "repuesto $n" } }
    Set-ItemProperty $par Completa $com -Type DWord; Set-ItemProperty $par Arranque $arr -Type DWord
    Set-Content $marca $este, $arranque -Encoding ASCII
    Write-Host ''; Write-Host 'PUESTO. Ahora hay que reiniciar. Despues, abre OTRA VEZ este mismo archivo.' -ForegroundColor Green
    Write-Host 'Pulsa Intro para reiniciar.'; Read-Host | Out-Null
    shutdown /r /t 3; exit
}
$script:completa = $true
Mide 'DESPUES'
Remove-Item $perfil -Recurse -Force -ErrorAction SilentlyContinue
Compress-Archive -Force -DestinationPath "$aqui\resultado.zip" -Path (@($sal) + @(Get-ChildItem "$aqui\foto*.jpg" -ErrorAction SilentlyContinue | ForEach-Object FullName))
Write-Host 'HECHO. Mandame resultado.zip' -ForegroundColor Green
