# Apunta cada 3 s la RAM, el disco y la CPU mientras se juega.  No instala ni cambia nada.
param([int]$Prueba = 0)
$ErrorActionPreference = 'SilentlyContinue'
$aqui = $PSScriptRoot; $sal = "$aqui\resultado.txt"
Remove-Item "$aqui\resultado.*", "$aqui\juego-*" -Force
function Di($t) { Write-Host $t; Add-Content -Path $sal -Value $t -Encoding UTF8 }
Add-Type -TypeDefinition @'
using System; using System.Diagnostics; using System.IO; using System.Runtime.InteropServices;
public static class Lento {
    [DllImport("user32.dll")] static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr v, out uint p);
    public static uint Delante() { uint p; GetWindowThreadProcessId(GetForegroundWindow(), out p); return p; }
    public static string Disco(string f, int trozo, int veces, bool salteado) {     // sin la cache de Windows
        byte[] b = new byte[trozo + 4096]; GCHandle h = GCHandle.Alloc(b, GCHandleType.Pinned); Random r = new Random(7);
        try {
            using (FileStream s = new FileStream(f, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete, 8, (FileOptions)0x20000000)) {
                int d = (int)((4096 - (h.AddrOfPinnedObject().ToInt64() & 4095)) & 4095); long hay = s.Length / trozo, n = 0, peor = 0;
                Stopwatch t = Stopwatch.StartNew();
                for (int i = 0; i < veces && i < hay; i++) { long a = t.ElapsedTicks; if (salteado) s.Position = (long)(r.NextDouble() * (hay - 1)) * trozo; n += s.Read(b, d, trozo); peor = Math.Max(peor, t.ElapsedTicks - a); }
                double seg = t.Elapsed.TotalSeconds;
                return string.Format("{0:0.0} MB/s, {1:0} lecturas/s, la peor {2:0.0} ms", n / 1048576.0 / seg, n / trozo / seg, peor * 1000.0 / Stopwatch.Frequency);
            }
        } catch (Exception e) { return "fallo: " + e.Message; } finally { h.Free(); }
    }
    public static string Ram() {
        byte[] a = new byte[33554432], b = new byte[33554432]; Buffer.BlockCopy(a, 0, b, 0, a.Length);
        Stopwatch t = Stopwatch.StartNew(); for (int i = 0; i < 8; i++) Buffer.BlockCopy(a, 0, b, 0, a.Length);
        return string.Format("{0:0} MB/s", 256 / t.Elapsed.TotalSeconds);
    }
}
'@
$so = Get-CimInstance Win32_OperatingSystem; $k = 'HKLM:\SYSTEM\CurrentControlSet\Services\T500Plataforma\Parameters'
Di "MEDIR, $(Get-Date -Format 'yyyy-MM-dd HH:mm'), encendida desde $($so.LastBootUpTime.ToString('HH:mm'))"
Di "RAM para Windows: $([int]($so.TotalVisibleMemorySize / 1024)) MB; bateria: $((Get-CimInstance Win32_Battery).BatteryStatus) (2 = con cargador), modo de CPU: $((Get-ItemProperty $k).CpuModo)"
Get-CimInstance Win32_PageFileUsage | ForEach-Object { Di "paginacion: $($_.Name), $($_.AllocatedBaseSize) MB, usados $($_.CurrentUsage), maximo $($_.PeakUsage)" }
Di "compresion de memoria: $((Get-MMAgent).MemoryCompression)"
Write-Host ''; Write-Host 'MIDIENDO.  Deja esta ventana abierta y:' -ForegroundColor Green
Write-Host '  1. Abre Mini Metro y juega 2 minutos.' -ForegroundColor Green
Write-Host '  2. Minimizalo, vuelve a abrirlo y juega otros 2 minutos.' -ForegroundColor Green
Write-Host '  3. Vuelve aqui y pulsa Intro (con el juego todavia abierto).' -ForegroundColor Green; Write-Host ''
$antes = @{}; $t0 = Get-Date; $n = 0
while ($true) {
    if ($Prueba) { if ($n -ge $Prueba) { break } } elseif ([Console]::KeyAvailable) { if ([Console]::ReadKey($true).Key -eq 'Enter') { break } }
    $n++
    $m = Get-CimInstance Win32_PerfFormattedData_PerfOS_Memory; $d = Get-CimInstance Win32_PerfFormattedData_PerfDisk_PhysicalDisk -Filter "Name='_Total'"
    $c = Get-CimInstance Win32_PerfFormattedData_PerfOS_Processor | Where-Object Name -ne '_Total' | Sort-Object { [int]$_.Name }
    $ahora = Get-Date; $seg = [Math]::Max(($ahora - $t0).TotalSeconds, 0.1); $t0 = $ahora; $nuevo = @{}
    $ps = Get-Process; $gasto = foreach ($p in $ps) { $s = $p.TotalProcessorTime.TotalSeconds; $nuevo[$p.Id] = $s; if ($antes.ContainsKey($p.Id)) { [pscustomobject]@{ N = $p.ProcessName; C = 100 * ($s - $antes[$p.Id]) / $seg } } }
    $antes = $nuevo; $de = [Lento]::Delante(); $fuera = ($ps | Where-Object Id -eq $de).ProcessName
    $j = $ps | Where-Object ProcessName -eq 'MiniMetro' | Select-Object -First 1; $z = $ps | Where-Object ProcessName -eq 'Memory Compression'
    Add-Content $sal -Encoding UTF8 ('{0:HH:mm:ss} libres {1} MB, pedidos {2} de {3}, comprimidos {4}; del disco {5} pag/s, al disco {6}, fallos {7}; disco lee {8} KB/s en {9}, escribe {10}, libre {11}%; CPU {12}; delante {13}; juego {14} de {15} MB; {16}' -f $ahora, $m.AvailableMBytes, [int]($m.CommittedBytes / 1MB), [int]($m.CommitLimit / 1MB), [int]($z.WorkingSet64 / 1MB), $m.PagesInputPersec, $m.PagesOutputPersec, $m.PageFaultsPersec, [int]($d.DiskReadBytesPersec / 1KB), $d.DiskReadsPersec, [int]($d.DiskWriteBytesPersec / 1KB), $d.PercentIdleTime, (($c | ForEach-Object PercentProcessorTime) -join ' '), $fuera, [int]($j.WorkingSet64 / 1MB), [int]($j.PrivateMemorySize64 / 1MB), (($gasto | Sort-Object C -Descending | Select-Object -First 5 | ForEach-Object { '{0} {1:0}' -f $_.N, $_.C }) -join ', '))
    Start-Sleep -Seconds 3
}
Write-Host 'Un momento...'
Di "temperatura de la CPU: $((Get-ItemProperty $k).TempCpu)"
Di 'Los que mas RAM tienen (MB: en la RAM / suyos):'
Get-Process | Sort-Object WorkingSet64 -Descending | Select-Object -First 25 | ForEach-Object { Di "  $($_.ProcessName) ($($_.Id)): $([int]($_.WorkingSet64 / 1MB)) / $([int]($_.PrivateMemorySize64 / 1MB))" }
$m = Get-CimInstance Win32_PerfFormattedData_PerfOS_Memory
Di "nucleo: con paginacion $([int]($m.PoolPagedBytes / 1MB)), sin paginacion $([int]($m.PoolNonpagedBytes / 1MB)), drivers $([int]($m.SystemDriverTotalBytes / 1MB)), modificadas $([int]($m.ModifiedPageListBytes / 1MB))"
Get-CimInstance Win32_PageFileUsage | ForEach-Object { Di "paginacion: usados $($_.CurrentUsage), maximo $($_.PeakUsage)" }
$g = Get-ChildItem "$env:windir\System32", "$env:windir\Fonts" -File | Where-Object Length -gt 16MB | Sort-Object Length -Descending | Select-Object -First 1
Di "disco ($($g.Name), $([int]($g.Length / 1MB)) MB): seguido $([Lento]::Disco($g.FullName, 1048576, 200, $false))"
Di "disco, trozos de 4 KB salteados: $([Lento]::Disco($g.FullName, 4096, 1500, $true))"
Di "copiar en la RAM: $([Lento]::Ram())"
foreach ($f in 'T500Gpu.log', 'T500Completa.log', 'T500Display.log', 'T500Plataforma.log') { Get-Content "$env:windir\$f" | Select-Object -Last 700 | Set-Content "$aqui\juego-$f" }
Compress-Archive -Force -DestinationPath "$aqui\resultado.zip" -Path @(Get-ChildItem "$aqui\resultado.txt", "$aqui\juego-*" | ForEach-Object FullName)
Write-Host ''; Write-Host 'LISTO.  Mandame resultado.zip.' -ForegroundColor Green
