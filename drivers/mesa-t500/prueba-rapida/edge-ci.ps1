# Edge en GitHub con nuestra DLL puesta en el sitio de WARP
$aqui = 'C:\p'; $sal = "$aqui\resultado.txt"; $perfil = "$env:TEMP\t500-edge"
function Di($t) { Write-Host $t }
$edge = "${env:ProgramFiles(x86)}\Microsoft\Edge\Application\msedge.exe"
Di "Edge $((Get-Item $edge).VersionInfo.ProductVersion)"; cd $aqui
. "$aqui\edge.ps1"
$env:MAS = ''; $m = '--use-angle=d3d11-warp', '--ignore-gpu-blocklist'
$env:T500_DDI11 = '2'
$ang = 'C:\p\angle'; $u = 'v37.2.0'; curl.exe -sSL -o e.zip "https://github.com/electron/electron/releases/download/$u/electron-$u-win32-x64.zip"; md $ang | Out-Null; tar -xf e.zip -C $ang libEGL.dll libGLESv2.dll d3dcompiler_47.dll; dir $ang | Format-Table Name, Length; Copy-Item "$env:GITHUB_WORKSPACE\T500Angle.exe" C:\p
'#### ANGLE con WARP'; .\T500Angle.exe /warp /carpeta $ang 2>&1
$s = "$env:windir\System32\d3d10warp.dll"
takeown /f $s | Out-Null; icacls $s /grant 'Administrators:F' | Out-Null; Move-Item $s "$s.ms" -Force; Copy-Item "$aqui\libgallium_d3d10.dll" $s; Copy-Item C:\p\libgallium_d3d10.pdb C:\Windows\System32
icacls $s /grant '*S-1-15-2-1:RX' '*S-1-15-2-2:RX' '*S-1-1-0:RX' | Out-Null; icacls $aqui /grant '*S-1-15-2-1:(OI)(CI)RX' '*S-1-15-2-2:(OI)(CI)RX' '*S-1-1-0:(OI)(CI)F' | Out-Null
$env:GALLIUM_DRIVER = 'softpipe'
$q = Start-Process .\T500CuboD3D.exe -ArgumentList '/warp 1 /prueba w.txt' -PassThru -RedirectStandardError w.err; $null = $q.Handle; if (-not $q.WaitForExit(60000)) { $q.Kill(); 'NO ACABA' } else { "salida $($q.ExitCode)" }; Get-Content w.err, w.txt | Select-Object -First 40

function Caidas {
  $cdb = 'C:\Program Files (x86)\Windows Kits\10\Debuggers\x64\cdb.exe'
  foreach ($d in Get-ChildItem "$perfil\Crashpad\reports\*.dmp" -ErrorAction SilentlyContinue | Select-Object -First 2) {
    "**** $($d.Name)"; & $cdb -z $d.FullName -y "C:\p;srv*C:\sim*https://msdl.microsoft.com/download/symbols" -c ".ecxr;kn 45;q" 2>&1 | Select-String -Pattern '^[0-9a-f]{2} |xception|^r[a-z0-9]+=' | ForEach-Object { "$_".Substring(0, [Math]::Min(200, "$_".Length)) }
  }
  Remove-Item "$perfil\Crashpad\reports\*.dmp" -ErrorAction SilentlyContinue
}



Copy-Item "$env:GITHUB_WORKSPACE\*.mp4", "$env:GITHUB_WORKSPACE\*.webm" C:\p
$env:T500_DDI11 = '2'; $env:MAS = '--disable-gpu-watchdog --disable-direct-composition --disable-software-rasterizer'; $env:T500_FICHERO = 'C:\p\tr'; $env:T500_DICE = $null
Prueba 'nuestra, H.264, nivel 11_0' 'h.mp4' $m
Prueba 'nuestra, VP9, nivel 11_0' 'v.webm' $m
foreach ($f in Get-ChildItem C:\p\tr-*) { "#### $($f.Name)"; Get-Content $f | Where-Object { $_ -notmatch '^  |FormatTr|QueryAdap' } | Group-Object | ForEach-Object { "$($_.Count) $($_.Name)" } | Select-Object -First 60 }
