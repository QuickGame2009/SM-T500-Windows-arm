# Pone las DLL nuevas, prueba el video de la GPU y abre un Edge aparte con varios videos y apunta quien los descodifica (por el protocolo de las herramientas de desarrollo).
$ErrorActionPreference = 'Continue'
$aqui = $PSScriptRoot; $sal = "$aqui\resultado.txt"; $perfil = "$env:TEMP\t500-edge"
function Di($t) { Write-Host $t; Add-Content -Path $sal -Value $t -Encoding UTF8 }
Remove-Item "$aqui\foto*.jpg", "$aqui\gpu*.txt", "$aqui\resultado.zip" -ErrorAction SilentlyContinue
Set-Content -Path $sal -Value "Video por la GPU, $(Get-Date -Format 'yyyy-MM-dd HH:mm')" -Encoding UTF8
# solo durante las pruebas
New-Item -ItemType Directory "$env:windir\T500Gpu" -Force | Out-Null; $lista = "$env:windir\T500Gpu\once.txt"; $como = if (Test-Path $lista) { Get-Content $lista -Raw } else { 'ninguno' }; Set-Content $lista 'ninguno' -Encoding ASCII     # al acabar se deja como estaba
foreach ($d in 'System32', 'SysWOW64') {
    foreach ($f in Get-ChildItem "$aqui\$d\*.dll" -ErrorAction SilentlyContinue | Sort-Object { $_.Name -notmatch '_' }, Name) {
        $dll = "$env:windir\$d\$($f.Name)"
        if ((Test-Path $dll) -and (Get-FileHash $dll).Hash -eq (Get-FileHash $f.FullName).Hash) { continue }
        if (Test-Path $dll) { Remove-Item "$dll.viejo*" -ErrorAction SilentlyContinue; Move-Item $dll "$dll.viejo$(Get-Random)" -ErrorAction SilentlyContinue }
        Copy-Item $f.FullName $dll -Force
        if ((Get-Item $dll -ErrorAction SilentlyContinue).Length -ne $f.Length) { Di "No puedo copiar $d\$($f.Name): reinicia y prueba otra vez."; exit 1 }
    }
}
Di 'DLL nuevas puestas'
if (Test-Path "$aqui\T500Venus") {
    Di 'driver de Venus nuevo...'
    foreach ($c in Get-ChildItem "$aqui\T500Venus\*.cer") { certutil -f -addstore Root $c.FullName | Out-Null; certutil -f -addstore TrustedPublisher $c.FullName | Out-Null }
    & "$aqui\T500Instalar.exe" quitar ROOT\T500Venus | Out-Null
    & "$aqui\T500Instalar.exe" instalar "$aqui\T500Venus\T500Venus.inf" ROOT\T500Venus | ForEach-Object { Di "  $_" }
    Start-Sleep 4
    $v = Get-PnpDevice -PresentOnly -ErrorAction SilentlyContinue | Where-Object Service -eq 'T500Venus' | Select-Object -First 1
    Di "Venus: $($v.Status), version $((Get-PnpDeviceProperty -InstanceId $v.InstanceId -KeyName DEVPKEY_Device_DriverVersion).Data)"
}
$env:T500_DDI11 = '2'; $env:T500_DICE = '1'
function Lanza($que, $exe, $o, $n, $seg, $max) {
    Di ''; Di "==== $que"
    $p = Start-Process "$aqui\$exe" -ArgumentList $o -WorkingDirectory $aqui -PassThru -NoNewWindow -RedirectStandardOutput "$aqui\$n.sal.txt" -RedirectStandardError "$aqui\$n.err.txt"; $null = $p.Handle
    if (-not $p.WaitForExit($seg * 1000)) { $p.Kill(); Di 'NO ACABA' } else { Di ('salida {0:X8}' -f $p.ExitCode) }
    Get-Content "$aqui\$n.sal.txt", "$aqui\$n.err.txt" -ErrorAction SilentlyContinue | Where-Object { $_ -notmatch 'FormatTranslate|GUIDs|^\[.*\{|GetCaps' } | Select-Object -First $max | ForEach-Object { Di "  $_" }
}
Remove-Item "$aqui\gpu*.txt" -ErrorAction SilentlyContinue
Lanza 'video con la GPU (nivel 11_0)' 'T500CuboD3D.exe' '/adreno /video /prueba gpu1.txt' 'gpu1' 90 40
Lanza 'Venus por Direct3D: H.264' 'T500Dxva.exe' 'h.mp4 /adreno' 'gpu3' 60 12
$env:T500_DICE = $null
. "$aqui\edge.ps1"
$edge = "${env:ProgramFiles(x86)}\Microsoft\Edge\Application\msedge.exe", "$env:ProgramFiles\Microsoft\Edge\Application\msedge.exe" | Where-Object { Test-Path $_ } | Select-Object -First 1
if (-not $edge) { Di 'No encuentro Edge.'; exit 1 }
Di "Edge $((Get-Item $edge).VersionInfo.ProductVersion)"
Di "H.264 de Windows: $((Get-ItemProperty 'HKLM:\SOFTWARE\Classes\CLSID\{62CE7E72-4C71-4D20-B15D-452831A87D9D}\InprocServer32').'(default)')"

# el proceso de Edge que descodifica va encerrado (LPAC): darle permiso para leer de Venus, solo hasta reiniciar
Add-Type -TypeDefinition @'
using System; using System.Runtime.InteropServices;
public static class Permiso {
  [DllImport("kernel32.dll", CharSet=CharSet.Unicode, SetLastError=true)] static extern IntPtr CreateFileW(string n, uint a, uint s, IntPtr p, uint c, uint f, IntPtr t);
  [DllImport("kernel32.dll")] static extern bool CloseHandle(IntPtr h);
  [DllImport("advapi32.dll", CharSet=CharSet.Unicode, SetLastError=true)] static extern bool ConvertStringSecurityDescriptorToSecurityDescriptorW(string s, uint r, out IntPtr sd, IntPtr n);
  [DllImport("advapi32.dll", SetLastError=true)] static extern bool SetKernelObjectSecurity(IntPtr h, uint q, IntPtr sd);
  public static int Pon(string n, string sddl) {
    IntPtr sd, h = CreateFileW(n, 0x60000, 3, IntPtr.Zero, 3, 0, IntPtr.Zero);
    if (h == new IntPtr(-1)) return Marshal.GetLastWin32Error();
    int e = 0;
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(sddl, 1, out sd, IntPtr.Zero) || !SetKernelObjectSecurity(h, 4, sd)) e = Marshal.GetLastWin32Error();
    CloseHandle(h); return e;
  }
}
'@
Di "Permiso para Venus: error $([Permiso]::Pon('\\.\T500Venus', 'D:P(A;;GA;;;SY)(A;;GA;;;BA)(A;;GR;;;WD)(A;;GR;;;AC)(A;;GR;;;RC)(A;;GR;;;S-1-15-2-2)')) (0 = bien)"
icacls $aqui /grant '*S-1-15-2-1:(OI)(CI)RX' '*S-1-15-2-2:(OI)(CI)RX' /q | Out-Null

$dib = 'T500Completa.log', 'T500Dibujo.log' | ForEach-Object { "$env:windir\$_" } | Where-Object { Test-Path $_ } | Sort-Object { (Get-Item $_).LastWriteTime } | Select-Object -Last 1; $antes = @(Get-Content $dib -ErrorAction SilentlyContinue).Count
$env:T500_DDI11 = '2'; Set-Content "$env:windir\T500Gpu\once.txt" 'msedge.exe 2' -Encoding ASCII
Prueba '1. H.264, Edge con nivel 11_0' 'h264.mp4' @()
Prueba '2. VP9, Edge con nivel 11_0' 'vp9.webm' @()
$script:otra = "setInterval(() => v.style.height = (45 + Math.random() * 43) + 'vh', 700)"
Prueba '3. VP9, cambiando de tamano' 'vp9.webm' @()
Prueba '4. H.264, cambiando de tamano' 'h264.mp4' @()
Set-Content $lista $como -Encoding ASCII; $env:T500_DDI11 = $null
Di ''; Di "==== $dib (lo que ha dicho el driver dentro de Edge)"; Get-Content $dib -ErrorAction SilentlyContinue | Select-Object -Skip $antes | Where-Object { $_ -notmatch 'imagen \d|CreateResource|unsupported format|^.{8} .{0,30}(memoria de|memoria est)' } | Select-Object -First 150 | ForEach-Object { Di "  $_" }
Di ''; Di '==== T500Venus.log'; Get-Content "$env:SystemRoot\T500Venus.log" -Tail 60 -ErrorAction SilentlyContinue | ForEach-Object { Di $_ }
Remove-Item $perfil -Recurse -Force -ErrorAction SilentlyContinue
Write-Host ''; Compress-Archive -Force -DestinationPath "$aqui\resultado.zip" -Path (@($sal) + @(Get-ChildItem "$aqui\foto*.jpg", "$aqui\registro*.txt", "$aqui\tarjeta*.json" -ErrorAction SilentlyContinue | ForEach-Object FullName))
Write-Host 'HECHO. Mandame resultado.zip' -ForegroundColor Green
