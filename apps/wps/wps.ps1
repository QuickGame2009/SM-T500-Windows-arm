# Mira por que falla el boton WPS: graba lo que hace Windows mientras se prueba.  No instala nada y no hace falta reiniciar.
$ErrorActionPreference = 'Continue'
$aqui = $PSScriptRoot; $sal = "$aqui\resultado.txt"; $log = "$env:windir\T500Wifi.log"; $tmp = "$env:TEMP\t500wps"
$script:nombres = @()
function Limpia($t) {      # sin direcciones, nombres de redes ni claves
    $t = $t -replace '(?i)([0-9a-f]{2}[:-]){5}[0-9a-f]{2}', '(direccion)' -replace '(?is)<keyMaterial>.*?(</keyMaterial>|$)', '(clave)' -replace '(?i)(passphrase|password|network ?key|clave[^:=]{0,20})\s*[:=]\s*\S+', '$1: (clave)'
    foreach ($n in $script:nombres) { if ($n.Length -ge 3) { $t = $t.Replace($n, '(red)') } }; $t
}
function Di($t) { Write-Host $t; Add-Content -Path $sal -Value (Limpia "$t") -Encoding UTF8 }
function Apunta($q) { $q | Out-String -Width 400 -Stream | Where-Object { $_.Trim() } | ForEach-Object { Add-Content $sal "  $(Limpia $_)" -Encoding UTF8 } }
Remove-Item $sal -Force -ErrorAction SilentlyContinue; Remove-Item $tmp -Recurse -Force -ErrorAction SilentlyContinue; New-Item -ItemType Directory $tmp | Out-Null

Add-Type -TypeDefinition @'
using System; using System.Collections.Generic; using System.Runtime.InteropServices; using System.Text;
public static class T500Wps {
    [DllImport("wlanapi.dll")] static extern uint WlanOpenHandle(uint v, IntPtr r, out uint n, out IntPtr h);
    [DllImport("wlanapi.dll")] static extern uint WlanCloseHandle(IntPtr h, IntPtr r);
    [DllImport("wlanapi.dll")] static extern uint WlanEnumInterfaces(IntPtr h, IntPtr r, out IntPtr l);
    [DllImport("wlanapi.dll")] static extern uint WlanGetNetworkBssList(IntPtr h, ref Guid g, IntPtr ssid, int tipo, bool seg, IntPtr r, out IntPtr l);
    [DllImport("wlanapi.dll")] static extern void WlanFreeMemory(IntPtr p);
    public class Red { public string Nombre, Que; public uint Mhz; public int Dbm; public bool Espera; }
    // las redes con WPS, tal como las ve Windows
    public static List<Red> Redes(out uint error) {
        List<Red> s = new List<Red>(); uint v; IntPtr h, l, b;
        error = WlanOpenHandle(2, IntPtr.Zero, out v, out h); if (error != 0) return s;
        error = WlanEnumInterfaces(h, IntPtr.Zero, out l);
        if (error == 0) {
            int n = Marshal.ReadInt32(l);
            for (int i = 0; i < n; i++) {
                byte[] g = new byte[16]; Marshal.Copy(new IntPtr(l.ToInt64() + 8 + 532 * i), g, 0, 16); Guid id = new Guid(g);
                error = WlanGetNetworkBssList(h, ref id, IntPtr.Zero, 3, false, IntPtr.Zero, out b); if (error != 0) continue;
                int k = Marshal.ReadInt32(b, 4);
                for (int j = 0; j < k; j++) {
                    IntPtr e = new IntPtr(b.ToInt64() + 8 + 360L * j); int t = Marshal.ReadInt32(e, 356); if (t <= 0 || t > 8192) continue;
                    byte[] ie = new byte[t]; Marshal.Copy(new IntPtr(e.ToInt64() + Marshal.ReadInt32(e, 352)), ie, 0, t);
                    string q = Wps(ie); if (q == null) continue;
                    int c = Math.Min(32, Math.Max(0, Marshal.ReadInt32(e, 0))); byte[] nom = new byte[c]; Marshal.Copy(new IntPtr(e.ToInt64() + 4), nom, 0, c);
                    Red r = new Red(); r.Nombre = Encoding.UTF8.GetString(nom); r.Que = q; r.Mhz = (uint)Marshal.ReadInt32(e, 92) / 1000; r.Dbm = Marshal.ReadInt32(e, 56); r.Espera = q.Contains("boton=01"); s.Add(r);
                }
                WlanFreeMemory(b);
            }
            WlanFreeMemory(l);
        }
        WlanCloseHandle(h, IntPtr.Zero); return s;
    }
    static string Wps(byte[] d) {
        for (int o = 0; o + 2 <= d.Length && o + 2 + d[o + 1] <= d.Length; o += 2 + d[o + 1]) {
            int f = o + 2 + d[o + 1]; if (d[o] != 221 || d[o + 1] < 4 || d[o + 2] != 0 || d[o + 3] != 0x50 || d[o + 4] != 0xF2 || d[o + 5] != 4) continue;
            StringBuilder s = new StringBuilder("WPS");
            for (int p = o + 6; p + 4 <= f; ) {
                int t = d[p] << 8 | d[p + 1], l = d[p + 2] << 8 | d[p + 3]; if (p + 4 + l > f) break;
                string x = BitConverter.ToString(d, p + 4, Math.Min(l, 16)).Replace("-", "");
                if (t == 0x104A) s.Append(" version=" + x); else if (t == 0x1044) s.Append(" estado=" + x); else if (t == 0x1041) s.Append(" boton=" + x); else if (t == 0x1012) s.Append(" modo=" + x);
                else if (t == 0x1053 || t == 0x1008) s.Append(" metodos=" + x); else if (t == 0x1047) s.Append(" uuid=" + x.Substring(0, Math.Min(2, x.Length)) + ".." + x.Substring(Math.Max(0, x.Length - 4))); else if (t == 0x1057) s.Append(" bloqueado=" + x); else if (t == 0x103C) s.Append(" bandas=" + x); else if (t == 0x103B) s.Append(" clase=" + x);
                p += 4 + l;
            }
            return s.ToString();
        }
        return null;
    }
}
'@
function VerRedes { $e = [uint32]0; $r = [T500Wps]::Redes([ref]$e); if ($e) { Di "  no se puede leer la lista de redes (error $e)" }; $r }
function Perfiles { @(netsh wlan show profiles | Select-String ' : (.+)$' | ForEach-Object { $_.Matches[0].Groups[1].Value.Trim() }) }
function Conectada { $m = netsh wlan show interfaces | Select-String '^\s+SSID\s+: (.+)$' | Select-Object -First 1; if ($m) { $m.Matches[0].Groups[1].Value.Trim() } }

Di "WPS, $(Get-Date -Format 'yyyy-MM-dd HH:mm')"
Di '######## 1. los servicios de Windows'
foreach ($n in 'wcncsvc', 'WlanSvc', 'EapHost', 'fdPHost', 'FDResPub', 'upnphost', 'SSDPSRV', 'WFDSConMgrSvc', 'DeviceAssociationService', 'KeyIso') {
    $s = Get-Service $n -ErrorAction SilentlyContinue; Di "  $n $(if ($s) { "$($s.Status), $($s.StartType)" } else { 'NO ESTA' })"
}
foreach ($f in 'wcncsvc.dll', 'WcnApi.dll', 'WcnNetsh.dll', 'wcnwiz.dll', 'WcnEapAuthProxy.dll', 'WcnEapPeerProxy.dll', 'eapphost.dll', 'wlansvc.dll', 'wlanapi.dll') { $x = Get-Item "$env:windir\System32\$f" -ErrorAction SilentlyContinue; Di "  $f $(if ($x) { $x.VersionInfo.FileVersionRaw } else { 'NO ESTA' })" }
Apunta (reg query 'HKLM\SOFTWARE\Policies\Microsoft\Windows\WCN' /s 2>$null)
Apunta (reg query 'HKLM\SOFTWARE\Microsoft\Wlansvc\AutoConfig' 2>$null)
$w = Get-Service wcncsvc -ErrorAction SilentlyContinue
if ($w) {
    if ($w.StartType -eq 'Disabled') { Set-Service wcncsvc -StartupType Manual; Di '  >> el servicio del WPS estaba DESACTIVADO: se activa' }
    try { Start-Service wcncsvc -ErrorAction Stop; Di '  el servicio del WPS arranca bien' } catch { Di "  >> el servicio del WPS NO ARRANCA: $($_.Exception.Message)" }
}

try { Start-Service EapHost -ErrorAction Stop; Di '  EapHost arranca bien' } catch { Di "  >> EapHost NO ARRANCA: $($_.Exception.Message)" }
Get-ChildItem 'HKLM:\SYSTEM\CurrentControlSet\Services\EapHost\Methods' -Recurse -ErrorAction SilentlyContinue | ForEach-Object { $d = "$($_.GetValue('PeerDllPath'))$($_.GetValue('AuthenticatorDllPath'))"; if ($d -match 'wcn') { Di "  metodo EAP del WPS: $($_.Name -replace '.*Methods\\', '') $d" } }
Di '######## 2. las redes con WPS que ve Windows'
$r = @(VerRedes); $script:nombres = @((@($r | ForEach-Object Nombre) + (Perfiles) + (Conectada)) | Where-Object { $_ } | Select-Object -Unique | Sort-Object Length -Descending)
foreach ($x in $r) { Di "  $($x.Mhz) MHz, $($x.Dbm) dBm: $($x.Que)" }

Write-Host ''; Write-Host 'Hace falta estar cerca del router, con su boton WPS a mano.' -ForegroundColor Yellow
$red = Read-Host 'Escribe el nombre de tu red de casa tal como sale en la lista (o deja vacio si ya la has olvidado)'
$copia = $false
if ($red -and (Perfiles) -contains $red) {
    netsh wlan export profile name="$red" key=clear folder="$tmp" | Out-Null; $copia = [bool](Get-ChildItem "$tmp\*.xml" -ErrorAction SilentlyContinue)
    if ($copia) { netsh wlan delete profile name="$red" | Out-Null; Write-Host 'Windows olvida tu red para la prueba.  La clave se guarda aqui y se vuelve a poner al acabar.' } else { Write-Host 'No se ha podido guardar la clave: olvida tu red a mano para probar.' }
    Di "  red olvidada para la prueba: $copia"
} else { Di '  la red no estaba guardada' }
netsh wlan disconnect | Out-Null

Di '######## 3. la prueba'
$prov = @(logman query providers | Select-String '^(Microsoft-Windows-(WCN|WLAN|EapHost|EapMethods|OneX|NWiFi|WiFiNetworkManager)\S*)\s+\{' | ForEach-Object { $_.Matches[0].Groups[1].Value } | Sort-Object -Unique)
# una grabacion por origen: si Windows no deja grabar alguno, los demas siguen
$graba = @(); $n = 0
foreach ($p in $prov) {
    $n++; logman stop "T500Wps$n" -ets 2>$null | Out-Null
    $o = logman create trace "T500Wps$n" -p $p 0xffffffffffffffff 0xff -o "$tmp\wps$n.etl" -ow -ets 2>&1
    if ($LASTEXITCODE) { Di "  no se puede grabar ${p}: $(($o -join ' ').Trim())" } else { $graba += "T500Wps$n" }
}
Di "  se graban $($graba.Count) de $($prov.Count): $($prov -join ', ')"
$ini = Get-Date
Write-Host ''
Write-Host '  1. Abre la lista de redes de Windows, elige tu red y pulsa Conectar.' -ForegroundColor Cyan
Write-Host '  2. Cuando pida la clave y diga que tambien puedes pulsar el boton del router, pulsa el boton.' -ForegroundColor Cyan
Write-Host '  3. No escribas la clave.  Espera a que se conecte o a que salga el error.' -ForegroundColor Cyan
Write-Host 'Cuando termine, vuelve a esta ventana y pulsa Intro.' -ForegroundColor Yellow
while ([Console]::KeyAvailable) { [Console]::ReadKey($true) | Out-Null }
$antes = ''; $t = [Diagnostics.Stopwatch]::StartNew()
while ($t.Elapsed.TotalMinutes -lt 6) {
    if ([Console]::KeyAvailable -and [Console]::ReadKey($true).Key -eq 'Enter') { break }
    $e = [uint32]0; $a = @([T500Wps]::Redes([ref]$e) | Where-Object Espera | Sort-Object Mhz | ForEach-Object { "$($_.Mhz) MHz $($_.Que)" }) -join ' | '
    if ($a -ne $antes) { Add-Content $sal "  $(Get-Date -Format 'HH:mm:ss') esperan: $(if ($a) { $a } else { 'ninguna' })" -Encoding UTF8; $antes = $a }
    $c = "$((Get-Service wcncsvc -ErrorAction SilentlyContinue).Status), EapHost $((Get-Service EapHost -ErrorAction SilentlyContinue).Status)"; if ("$c" -ne "$cAntes") { Add-Content $sal "  $(Get-Date -Format 'HH:mm:ss') servicio del WPS: $c" -Encoding UTF8; $cAntes = $c }
    Start-Sleep -Milliseconds 700
}
$b = Read-Host 'Que ha pasado?  1 = se ha conectado con el boton, 2 = no sale el mensaje del boton, 3 = sale un error, 4 = se queda esperando'; Di "resultado: $b"
if ($b -eq '3') { $b = Read-Host 'Copia aqui lo que dice el error'; Di "error en pantalla: $b" }
foreach ($g in $graba) { logman stop $g -ets | Out-Null }
$fin = Get-Date
$ahora = Conectada; Di "conectada: $(if ($ahora) { 'si' } else { 'no' })"
if ($copia -and -not ((Perfiles) -contains $red)) { Get-ChildItem "$tmp\*.xml" | ForEach-Object { netsh wlan add profile filename="$($_.FullName)" user=all | Out-Null }; Di "  red puesta otra vez: $((Perfiles) -contains $red)"; if (-not $ahora) { netsh wlan connect name="$red" | Out-Null } }
if (-not $copia -or (Perfiles) -contains $red) { Remove-Item "$tmp\*.xml" -Force -ErrorAction SilentlyContinue }

Di '######## 4. lo que ha hecho Windows'
Write-Host 'Leyendo la grabacion (puede tardar un minuto)...'
$ev = @(Get-ChildItem "$tmp\*.etl" | ForEach-Object { Get-WinEvent -Path $_.FullName -Oldest -ErrorAction SilentlyContinue }); Di "  $($ev.Count) sucesos"
Apunta ($ev | Group-Object ProviderName | Sort-Object Count -Descending | ForEach-Object { "$($_.Count) $($_.Name)" })
function Linea($x) { $m = "$($x.Message)"; if (-not $m) { $m = "datos: $(($x.Properties | ForEach-Object { if ($_.Value -is [byte[]]) { "[$($_.Value.Length) bytes]" } else { "$($_.Value)" } }) -join '; ')" }; $m = $m -replace '\s+', ' '; "$($x.TimeCreated.ToString('HH:mm:ss.fff')) $($x.ProviderName -replace 'Microsoft-Windows-', '') $($x.Id) $($m.Substring(0, [Math]::Min(420, $m.Length)))" }
function Junta($l) { $u = ''; $n = 0; foreach ($x in $l) { $s = $x.Substring(13); if ($s -eq $u) { $n++; continue }; if ($n) { "      (repetido $n veces mas)" }; $n = 0; $u = $s; $x }; if ($n) { "      (repetido $n veces mas)" } }
$wcn = @($ev | Where-Object { $_.ProviderName -match 'WCN' }); Di "  -- WPS ($($wcn.Count))"; Apunta (Junta ($wcn | Select-Object -Last 400 | ForEach-Object { Linea $_ }))
$dem = @($ev | Where-Object { $_.ProviderName -notmatch 'WCN' } | ForEach-Object { Linea $_ } | Where-Object { $_ -match '(?i)wps|wcn|push|boton|bot.n|pbc|fail|error|reason|causa|0x8|connect|conex' }); Di "  -- lo demas ($($dem.Count))"; Apunta (Junta ($dem | Select-Object -Last 350))
Di '  -- errores de Windows durante la prueba'
foreach ($l in 'System', 'Application') { Apunta (Get-WinEvent -FilterHashtable @{ LogName = $l; StartTime = $ini; EndTime = $fin; Level = 1, 2, 3 } -MaxEvents 30 -ErrorAction SilentlyContinue | ForEach-Object { Linea $_ }) }
Di '  -- registros de Windows'
foreach ($l in @(Get-WinEvent -ListLog '*WCN*', '*WLAN-AutoConfig*' -ErrorAction SilentlyContinue | Where-Object RecordCount)) { Apunta (Get-WinEvent -FilterHashtable @{ LogName = $l.LogName; StartTime = $ini } -MaxEvents 60 -ErrorAction SilentlyContinue | ForEach-Object { Linea $_ }) }
Di '######## 5. registro del driver'
Apunta (Get-Content $log -ErrorAction SilentlyContinue | Select-Object -Last 120)
Remove-Item "$tmp\*.etl" -Force -ErrorAction SilentlyContinue
if (Get-ChildItem "$tmp\*.xml" -ErrorAction SilentlyContinue) { Write-Host "OJO: no se ha podido volver a poner tu red.  Escribe la clave al conectarte." -ForegroundColor Yellow; Remove-Item "$tmp\*.xml" -Force }
Write-Host ''; Write-Host 'Listo.  Mandame resultado.txt.' -ForegroundColor Green
