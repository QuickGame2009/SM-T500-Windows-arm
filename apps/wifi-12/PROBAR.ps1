# 1: abre la zona con cobertura inalambrica para conectar un movil.  2: entra en el grupo del PC por Wi-Fi Direct, como con la version 8.  No instala nada ni reinicia.
$ErrorActionPreference = 'Continue'; $aqui = $PSScriptRoot; $log = "$env:windir\T500Wifi.log"; $par = 'HKLM:\SYSTEM\CurrentControlSet\Services\T500Wifi\Parameters'; $t = "$aqui\t"; $zip = "$aqui\wifi12.zip"; $sal = "$t\resultado.txt"
Remove-Item $t, $zip -Recurse -Force -ErrorAction SilentlyContinue; New-Item -ItemType Directory $t -Force | Out-Null
function Di($x, $c = 'Gray') { Write-Host $x -ForegroundColor $c; Add-Content $sal $x -Encoding UTF8 }
function Apunta($x) { Add-Content $sal $x -Encoding UTF8 }
function Lineas($f) { try { $s = New-Object IO.FileStream $f, 'Open', 'Read', 'ReadWrite, Delete'; $r = New-Object IO.StreamReader $s; $l = $r.ReadToEnd() -split "`r?`n"; $r.Close(); $l } catch { @() } }
Add-Type -AssemblyName System.Runtime.WindowsRuntime
$global:asTask = ([WindowsRuntimeSystemExtensions].GetMethods() | Where-Object { $_.Name -eq 'AsTask' -and $_.GetParameters().Count -eq 1 -and $_.GetParameters()[0].ParameterType.Name -eq 'IAsyncOperation`1' })[0]
function Espera($op, $tipo, $seg) { $k = $global:asTask.MakeGenericMethod($tipo).Invoke($null, @($op)); if (-not $k.Wait($seg * 1000)) { throw "no acaba en $seg s" }; $k.Result }
Di "WI-FI 12, $(Get-Date -Format 'yyyy-MM-dd HH:mm')"
$k = Get-ItemProperty $par -ErrorAction SilentlyContinue
Apunta "Directa $($k.Directa) DirectaVa $($k.DirectaVa) Hecho $($k.Hecho) Fallos $($k.Fallos)"
$n0 = [Math]::Max(0, @(Lineas $log).Count - 1)
function Caida { [bool]@(Lineas $log | Where-Object { $_ -match 'SE HA CAIDO wlan_process' }).Count }
$red = Test-Connection 1.1.1.1 -Count 2 -Quiet; Di "Internet: $(if ($red) { 'bien' } else { 'NO' })"
Apunta '#### adaptadores'; Get-NetAdapter -IncludeHidden -ErrorAction SilentlyContinue | Where-Object { $_.InterfaceDescription -match 'Direct|T500|Wi-Fi' } | ForEach-Object { Apunta "  $($_.Name) | $($_.InterfaceDescription) | $($_.Status) | oculto $($_.Hidden)" }
$q = Get-PnpDevice -PresentOnly -ErrorAction SilentlyContinue | Where-Object Service -eq T500Wifi | Select-Object -First 1; if ($q) { Apunta "#### driver $((Get-PnpDeviceProperty -InstanceId $q.InstanceId -KeyName DEVPKEY_Device_DriverVersion -ErrorAction SilentlyContinue).Data), estado $($q.Status) $($q.Problem)"; $cl = (Get-PnpDeviceProperty -InstanceId $q.InstanceId -KeyName DEVPKEY_Device_Driver -ErrorAction SilentlyContinue).Data; Apunta "  conexiones: $((Get-ItemProperty "HKLM:\SYSTEM\CurrentControlSet\Control\Class\$cl" -ErrorAction SilentlyContinue).NumberOfNetworkInterfaces)" }
Apunta '#### netsh'; netsh wlan show wirelesscapabilities | ForEach-Object { Apunta "  $_" }
$v = @(Lineas $log | Where-Object { $_ -match 'Wi-Fi Direct ofrecido|conexiones que admite|Windows lo usa|no lo usa|aparato de Wi-Fi Direct|tarjeta de Wi-Fi Direct' } | Select-Object -Last 5); $v | ForEach-Object { Di "  $_" }
Di "Relevo: $(if (Lineas $log | Where-Object { $_ -match 'RADIO LISTA por relevo' }) { 'SI, el driver se cambio sin reiniciar' } else { 'no' })"
# ---- 1. zona con cobertura ----
Di ''; Di '1. ZONA CON COBERTURA INALAMBRICA' Cyan
try {
    $null = [Windows.Networking.NetworkOperators.NetworkOperatorTetheringManager, Windows.Networking.NetworkOperators, ContentType = WindowsRuntime]; $null = [Windows.Networking.Connectivity.NetworkInformation, Windows.Networking.Connectivity, ContentType = WindowsRuntime]
    $perfil = [Windows.Networking.Connectivity.NetworkInformation]::GetInternetConnectionProfile()
    if (-not $perfil) { throw 'la tablet no tiene internet' }
    Apunta "  se puede: $([Windows.Networking.NetworkOperators.NetworkOperatorTetheringManager]::GetTetheringCapabilityFromConnectionProfile($perfil))"
    $man = [Windows.Networking.NetworkOperators.NetworkOperatorTetheringManager]::CreateFromConnectionProfile($perfil); $tipo = [Windows.Networking.NetworkOperators.NetworkOperatorTetheringOperationResult]
    $r = Espera ($man.StartTetheringAsync()) $tipo 60; Di "  abrir: $($r.Status) $($r.AdditionalErrorMessage)" $(if ("$($r.Status)" -eq 'Success') { 'Green' } else { 'Red' })
    if ("$($r.Status)" -eq 'Success') {
        $ap = $man.GetCurrentAccessPointConfiguration()
        Write-Host ''; Write-Host "  Conecta el movil a la red:  $($ap.Ssid)" -ForegroundColor Yellow; Write-Host "  Contrasena:                 $($ap.Passphrase)" -ForegroundColor Yellow; Write-Host '  Esperando hasta 2 minutos...'
        $t0 = Get-Date; while (-not $man.ClientCount -and ((Get-Date) - $t0).TotalSeconds -lt 120 -and -not $env:T500_PRUEBA) { Start-Sleep 1 }
        Di "  aparatos conectados: $($man.ClientCount), a los $([int]((Get-Date) - $t0).TotalSeconds) s" $(if ($man.ClientCount) { 'Green' } else { 'Yellow' })
        if ($man.ClientCount) {
            Write-Host ''; Write-Host '  Quita los datos moviles en el movil y abre una web o un test de velocidad AHORA.' -ForegroundColor Yellow; Write-Host '  Mido la CPU y la velocidad durante 40 segundos...'
            $wifi = (Get-NetAdapter -Name 'Wi-Fi' -ErrorAction SilentlyContinue).Name; $a = Get-NetAdapterStatistics -Name $wifi -ErrorAction SilentlyContinue; $max = 0; $cpu = @(); Apunta '  CPU % y Mbit/s de bajada por el Wi-Fi de casa, cada segundo:'
            for ($i = 0; $i -lt 40; $i++) { $h = Get-Date; Start-Sleep 1; $b = Get-NetAdapterStatistics -Name $wifi -ErrorAction SilentlyContinue; $m = [Math]::Round(($b.ReceivedBytes - $a.ReceivedBytes) * 8 / 1e6 / ((Get-Date) - $h).TotalSeconds, 1); $a = $b; $c = [int](Get-CimInstance Win32_PerfFormattedData_PerfOS_Processor -Filter "Name='_Total'" -ErrorAction SilentlyContinue).PercentProcessorTime; $cpu += $c; if ($m -gt $max) { $max = $m }; Apunta "    $c  $m" }
            Di "  velocidad maxima: $max Mbit/s;  CPU media: $([int]($cpu | Measure-Object -Average).Average) %"
            $q = Read-Host '  Tenia internet el movil? (S/N)'; Apunta "  el movil tenia internet: $q"
        }
        Apunta '  #### direcciones con la zona abierta'; ipconfig | ForEach-Object { Apunta "    $_" }
        $r = Espera ($man.StopTetheringAsync()) $tipo 60; Di "  cerrar: $($r.Status)"
    }
} catch { Di "  zona: $($_.Exception.Message) $($_.Exception.InnerException.Message)" Red }
Start-Sleep 3; $red = Test-Connection 1.1.1.1 -Count 2 -Quiet; Di "  internet despues: $(if ($red) { 'bien' } else { 'NO' })"
# ---- 2. Wi-Fi Direct con el PC ----
Di ''; Di '2. WI-FI DIRECT CON EL PC' Cyan
$caida = Caida; $sinpc = $false
if (-not $caida -and -not $env:T500_PRUEBA) { $sinpc = (Read-Host 'Tienes el PC a mano para esta parte? (S/N)') -notmatch '^[sS]' }
if ($sinpc) { Di '  sin PC: se salta' 'Yellow'; $caida = $true } elseif ($caida) { Di '  la radio se ha caido: esta parte no se puede probar.  Reinicia la tablet para recuperar el Wi-Fi.' Red }
if (-not $caida -and -not $env:T500_PRUEBA) { Write-Host ''; Write-Host 'En el PC, abre la app Conectar y dejala esperando.  Si al probar sale un aviso, en el PC o aqui, aceptalo.' -ForegroundColor Yellow; Read-Host 'Cuando este, pulsa Intro' | Out-Null }
$lista = @()
if (-not $caida) { try {
    $null = [Windows.Devices.WiFiDirect.WiFiDirectDevice, Windows.Devices.WiFiDirect, ContentType = WindowsRuntime]; $null = [Windows.Devices.Enumeration.DeviceInformation, Windows.Devices.Enumeration, ContentType = WindowsRuntime]
    $sel = [Windows.Devices.WiFiDirect.WiFiDirectDevice]::GetDeviceSelector([Windows.Devices.WiFiDirect.WiFiDirectDeviceSelectorType]::AssociationEndpoint)
    Di 'Buscando con Windows...'
    for ($v = 1; $v -le 4 -and -not $lista.Count; $v++) { $lista = @(Espera ([Windows.Devices.Enumeration.DeviceInformation]::FindAllAsync($sel)) ([Windows.Devices.Enumeration.DeviceInformationCollection]) 60); Apunta "  busqueda $v`: $($lista.Count), $(Get-Date -Format 'HH:mm:ss')"; if (-not $lista.Count) { Write-Host "  busqueda $v de 4: nada"; Start-Sleep 3 } }
    Di "Windows encuentra $($lista.Count) aparatos" $(if ($lista.Count) { 'Green' } else { 'Yellow' }); foreach ($d in $lista) { Di "  $($d.Name)"; Apunta "    $($d.Id) se puede emparejar $($d.Pairing.CanPair) ya lo esta $($d.Pairing.IsPaired)" }
} catch { Di "  buscar: $($_.Exception.Message) $($_.Exception.InnerException.Message)" Red } }
if ($lista.Count) {
    $d = $lista[0]
    if ($lista.Count -gt 1 -and -not $env:T500_PRUEBA) { for ($i = 0; $i -lt $lista.Count; $i++) { Write-Host "  $($i + 1). $($lista[$i].Name)" }; $r = 0; if ([int]::TryParse((Read-Host 'Cual es tu PC? (numero)'), [ref]$r) -and $r -ge 1 -and $r -le $lista.Count) { $d = $lista[$r - 1] } }
    $ping = Start-Job { param($f) while ($true) { $r = Test-Connection 1.1.1.1 -Count 1 -ErrorAction SilentlyContinue; Add-Content $f "$(Get-Date -Format 'HH:mm:ss') $(if ($r) { "$($r.ResponseTime) ms" } else { 'NO' })"; Start-Sleep 1 } } -ArgumentList "$t\internet.txt"
    Di "Pidiendo emparejarse con $($d.Name)...  (puede tardar medio minuto)"
    Write-Host '  MIRA EL PC: si pregunta si dejas que se conecte, di que si.' -ForegroundColor Yellow
    try { $r = Espera ($d.Pairing.PairAsync()) ([Windows.Devices.Enumeration.DevicePairingResult]) 60; Di "  emparejar: $($r.Status)" } catch { Di "  emparejar: $($_.Exception.Message) $($_.Exception.InnerException.Message)" }
    try { $r = Espera ([Windows.Devices.WiFiDirect.WiFiDirectDevice]::FromIdAsync($d.Id)) ([Windows.Devices.WiFiDirect.WiFiDirectDevice]) 60; Di "  conectar: $(if ($r) { $r.ConnectionStatus } else { 'nada' })"
        if ($r) { foreach ($e in $r.GetConnectionEndpointPairs()) { $ip = "$($e.RemoteHostName)"; Di "  el PC contesta por Wi-Fi Direct: $(if (Test-Connection $ip -Count 4 -Quiet) { 'SI' } else { 'no' })"; Apunta "    $($e.LocalHostName) -> $ip"; Test-Connection $ip -Count 20 -ErrorAction SilentlyContinue | ForEach-Object { Apunta "    $($_.ResponseTime) ms" } } } } catch { Di "  conectar: $($_.Exception.Message) $($_.Exception.InnerException.Message)" }
}
Apunta "fin de las pruebas $(Get-Date -Format 'HH:mm:ss')"
Apunta '#### direcciones'; ipconfig | ForEach-Object { Apunta "  $_" }
Write-Host 'Mirando si vuelve internet, hasta un minuto...'; $red2 = $false; $segs = 0; for ($i = 0; $i -lt 15; $i++) { Start-Sleep 2; $red2 = Test-Connection 1.1.1.1 -Count 1 -Quiet; Apunta "  $(Get-Date -Format 'HH:mm:ss') internet $red2, tarjeta $((Get-NetAdapter -Name 'Wi-Fi' -ErrorAction SilentlyContinue).Status)"; if ($red2 -and ++$segs -ge 3) { break } }
if (-not $caida -and -not $env:T500_PRUEBA) { $av = Read-Host 'Ha salido algun aviso en el PC? (S/N)'; Apunta "aviso en el PC: $av" }
$l = @(Lineas $log | Select-Object -Skip $n0)
Di "Peticion enviada: $(if ($l -match 'DIRECTO: la trama ha llegado') { 'SI' } else { 'no' });  contesta: $(if ($l -match 'CONTESTA') { 'SI' } else { 'no' });  entra para pedir la clave: $(if ($l -match 'DENTRO DEL GRUPO para') { 'SI' } else { 'no' });  entra con la clave: $(if ($l -match 'DENTRO DEL GRUPO,') { 'SI' } else { 'no' })"
Di "Internet al acabar: $(if ($red2) { 'bien' } else { 'NO' })"
if ($ping) { Stop-Job $ping; Remove-Job $ping -Force }
Lineas $log | Select-Object -Last 4000 | Set-Content "$t\T500Wifi.log" -Encoding UTF8
Get-WinEvent -FilterHashtable @{ LogName = 'Microsoft-Windows-WLAN-AutoConfig/Operational'; StartTime = (Get-Date).AddMinutes(-30) } -ErrorAction SilentlyContinue | Sort-Object TimeCreated | ForEach-Object { "$($_.TimeCreated.ToString('HH:mm:ss')) $($_.Id) $(($_.Message -replace '\s+', ' '))" } | Set-Content "$t\wlan.txt" -Encoding UTF8
Get-WinEvent -FilterHashtable @{ LogName = 'System'; StartTime = (Get-Date).AddMinutes(-30) } -ErrorAction SilentlyContinue | Where-Object { $_.ProviderName -match 'NDIS|WiFi|Wlan|NetAdapter|PnP|T500|Service Control' } | Sort-Object TimeCreated | ForEach-Object { "$($_.TimeCreated.ToString('HH:mm:ss')) $($_.ProviderName) $($_.Id) $(($_.Message -replace '\s+', ' '))" } | Set-Content "$t\sistema.txt" -Encoding UTF8
Copy-Item "$env:windir\T500Wifi-antes.log", "$env:windir\T500Wifi-relevo.log" $t -ErrorAction SilentlyContinue
Compress-Archive "$t\*" $zip -Force; Remove-Item $t -Recurse -Force
Write-Host ''; Write-Host 'LISTO.  Mandame wifi12.zip, de esta misma carpeta.' -ForegroundColor Green
