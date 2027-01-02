# Solo mira cuanto ha gastado SysMain en este encendido.  Si ha gastado mucho, le quita la precarga y comprueba que Windows lo guarda.
$aqui = $PSScriptRoot; $sal = "$aqui\resultado-mirar.txt"; $k = 'HKLM:\SYSTEM\CurrentControlSet\Control\Session Manager\Memory Management\PrefetchParameters'
function Di($x) { Write-Host $x; Add-Content $sal $x -Encoding UTF8 }
$e = [int]((Get-Date) - (Get-CimInstance Win32_OperatingSystem).LastBootUpTime).TotalSeconds; $s = Get-CimInstance Win32_Service -Filter "Name='SysMain'"
$t = if ($s.ProcessId) { (Get-Process -Id $s.ProcessId).TotalProcessorTime.TotalSeconds } else { 0 }
Di ('{0}: a los {1} s de encender, {2:0.0} s de procesador; EnableSuperfetch "{3}"; {4}' -f (Get-Date -Format 'dd HH:mm'), $e, $t, (Get-ItemProperty $k).EnableSuperfetch, $s.State)
if ($e -lt 300) { Di 'Es pronto: abrelo otra vez cuando lleve mas de 5 minutos encendida.' }
elseif ($t -lt 60) { Di 'Bien: casi no ha gastado.' }
else {
  Di 'Ha gastado mucho.  Pongo el ajuste otra vez:'
  Di "  $(reg.exe add 'HKLM\SYSTEM\CurrentControlSet\Control\Session Manager\Memory Management\PrefetchParameters' /v EnableSuperfetch /t REG_DWORD /d 0 /f 2>&1)"
  Di "  se lee: $((Get-ItemProperty $k).EnableSuperfetch)"; Start-Sleep 20; Di "  a los 20 s: $((Get-ItemProperty $k).EnableSuperfetch).  Reinicia y vuelve a mirar a los 5 minutos."
}
Write-Host "Mandame resultado-mirar.txt." -ForegroundColor Green
