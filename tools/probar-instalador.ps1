# probar-instalador.ps1 - prueba en GitHub de la ventana de INSTALADOR.cmd con una tablet de mentira: no toca ningun disco.
$ErrorActionPreference = 'Stop'
$raiz = Split-Path -Parent $PSScriptRoot; $k = Join-Path $env:RUNNER_TEMP 'kit de prueba'
New-Item -ItemType Directory -Force "$k\platform-tools", "$k\windows", "$k\binarios" | Out-Null
Copy-Item "$raiz\scripts" $k -Recurse -Force; Copy-Item "$raiz\binarios\*.img" "$k\binarios"
Add-Type -OutputType ConsoleApplication -OutputAssembly "$k\platform-tools\adb.exe" -TypeDefinition @'
using System; using System.IO;
class P { static int Main(string[] a) { string s = string.Join(" ", a);
  if (s.Contains("get-state")) Console.WriteLine("recovery"); else if (s.EndsWith("shell id")) Console.WriteLine("uid=0(root)");
  else if (s.Contains("cmdline")) Console.WriteLine("androidboot.em.model=SM-T500 msm_drm.dsi_display0=mdss_dsi_hx83102e_lide_hsd_video:"); else if (s.Contains("capacity")) Console.WriteLine("78");
  else if (a[0] == "pull") File.WriteAllBytes(a[2], new byte[131072]); return 0; } }
'@
# preparar y aplicar, de mentira: solo ensenan con que se les llama
Set-Content "$k\windows\preparar-imagen.ps1" 'param([string]$Origen, [string]$Firmware, [switch]$BypassNRO); cmd /c "echo aviso de prueba 1>&2"; cmd /c ver; Write-Host "origen=[$Origen] fw=$(Test-Path $Firmware) nro=$BypassNRO"; New-Item -ItemType Directory -Force "$PSScriptRoot\..\imagen" | Out-Null; Set-Content "$PSScriptRoot\..\imagen\install.wim" x'
Set-Content "$k\windows\apply-windows.cmd" "@echo off`r`necho aplicar [%~1] [%~2] [%~3] si=%T500_SI%`r`necho error de prueba 1>&2`r`nexit /b 7" -Encoding ascii
$wim = "$k\mi install.wim"; Set-Content $wim x
$g = [IO.File]::ReadAllText("$k\scripts\instalador.ps1")
$g = $g.Replace('[void]$f.ShowDialog(); $t.Stop()', @"
`$cop.Checked = `$false; `$iso.Text = '$wim'; `$script:fase = 0; `$n0 = Get-Date
`$tt = New-Object Windows.Forms.Timer; `$tt.Interval = 700
`$tt.Add_Tick({
  if (`$script:fase -eq 0 -and `$b1.Enabled) { `$script:fase = 1; `$b1.PerformClick() }
  elseif ((`$script:fase -eq 1 -and -not `$script:pr) -or ((Get-Date) - `$n0).TotalSeconds -gt 90) {
    `$m = New-Object Drawing.Bitmap `$f.Width, `$f.Height; `$f.DrawToBitmap(`$m, (New-Object Drawing.Rectangle 0, 0, `$f.Width, `$f.Height)); `$m.Save('$k\ventana.png'); Set-Content '$k\ventana.txt' (`$tab.Text, `$pa.Text, "instalar=`$(`$b2.Enabled)", `$txt.Text) -Encoding UTF8; `$tt.Stop(); `$f.Close() } })
`$tt.Start(); [void]`$f.ShowDialog(); `$t.Stop()
"@)
[IO.File]::WriteAllText("$k\scripts\instalador.ps1", $g, (New-Object Text.UTF8Encoding $true))
$p = Start-Process powershell.exe "-NoProfile -STA -ExecutionPolicy Bypass -File `"$k\scripts\instalador.ps1`"" -PassThru -RedirectStandardError "$k\err.txt"
if (-not $p.WaitForExit(150000)) { $p.Kill(); Write-Host 'la ventana no termina' }
Get-Content "$k\err.txt"; $r = Get-Content "$k\ventana.txt" -Encoding UTF8 -Raw; Write-Host $r
# la llamada a apply-windows.cmd, tal cual esta escrita
$l = (Get-Content "$k\scripts\instalador-tareas.ps1" -Encoding UTF8 | Where-Object { $_ -match "Lanza 'Aplicar Windows'" })
Set-Content "$k\ap.ps1" "`$ErrorActionPreference='Stop'; `$kit='$k'; `$wim='$wim'; `$w='K'; `$s='J'; `$env:T500_SI='1'`r`nfunction Lanza([string]`$Que, [scriptblock]`$Hacer) { `$global:LASTEXITCODE = 0; & `$Hacer; Write-Host `"codigo `$LASTEXITCODE`" }`r`n$l"
$q = (& powershell.exe -NoProfile -ExecutionPolicy Bypass -File "$k\ap.ps1") -join "`n"; Write-Host $q
Copy-Item "$k\ventana.png", "$k\ventana.txt" $env:GITHUB_WORKSPACE
if ($r -notmatch 'PREPARADO' -or $r -notmatch [regex]::Escape("origen=[$wim] fw=True nro=True") -or $r -notmatch 'instalar=True') { throw 'la ventana no ha hecho lo que debia' }
if ($q -notmatch [regex]::Escape("aplicar [$wim] [K] [J] si=1") -or $q -notmatch 'codigo 7') { throw 'apply-windows no recibe lo que debe' }
Write-Host 'BIEN'
