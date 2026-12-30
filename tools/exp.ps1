# probar-formateo.ps1 - prueba en GitHub del paso "Instalar" completo sobre un disco virtual con la tabla de particiones DE FABRICA de la SM-T500.
# adb y apply-windows.cmd son de mentira; montar-tablet.ps1 es el de verdad.  Comprueba que solo se tocan las particiones 76 y 80.
$ErrorActionPreference = 'Stop'
if (-not $env:GITHUB_ACTIONS) { throw 'Solo para GitHub: crea discos virtuales.' }
$raiz = Split-Path -Parent $PSScriptRoot; $k = Join-Path $env:RUNNER_TEMP 'kit formateo'
New-Item -ItemType Directory -Force "$k\platform-tools", "$k\windows", "$k\imagen" | Out-Null
Copy-Item "$raiz\scripts" $k -Recurse -Force; Set-Content "$k\imagen\install.wim" x
$uefi = (Get-ChildItem "$raiz\binarios\Mu-*.img" | Sort-Object Name | Select-Object -Last 1).FullName
Copy-Item "$PSScriptRoot\tabla-fabrica.txt" "$k\tabla.txt"
Add-Type -OutputType ConsoleApplication -OutputAssembly "$k\platform-tools\adb.exe" -TypeDefinition @'
using System; using System.IO; using System.Security.Cryptography;
class P { static int Main(string[] a) { string s = string.Join(" ", a), d = AppDomain.CurrentDomain.BaseDirectory;
  if (s.Contains("get-state")) Console.WriteLine("recovery"); else if (s.EndsWith("shell id")) Console.WriteLine("uid=0(root)");
  else if (s.Contains("cmdline")) Console.WriteLine("androidboot.em.model=SM-T500 msm_drm.dsi_display0=mdss_dsi_hx83102e_lide_hsd_video:"); else if (s.Contains("capacity")) Console.WriteLine("78");
  else if (a[0] == "push" && s.Contains("uefi.img")) File.Copy(a[1], d + "uefi.img", true);
  else if (s.EndsWith("suma.sh") && a[0] != "push" || s.EndsWith("uefi.sh") && a[0] != "push") Console.WriteLine(BitConverter.ToString(SHA256.Create().ComputeHash(File.ReadAllBytes(d + "uefi.img"))).Replace("-", "").ToLower() + "  -");
  else if (s.EndsWith("layout.sh") && a[0] != "push") { foreach (string l in File.ReadAllLines(d + "..\\tabla.txt")) { string[] c = l.Split(' '); if (c[0] == "#") continue; long i = long.Parse(c[2]), f = long.Parse(c[3]); Console.WriteLine("PART " + c[1] + " /dev/block/mmcblk0p" + c[0] + " " + i + " " + (f - i + 1)); } Console.WriteLine("DISK mmcblk0 122142720"); }
  return 0; } }
'@
Set-Content "$k\windows\apply-windows.cmd" "@echo off`r`necho aplicar [%~1] [%~2] [%~3] si=%T500_SI%`r`necho win> %~2:\prueba.txt`r`necho esp> %~3:\prueba.txt`r`nexit /b 0" -Encoding ascii
# el disco virtual no se llama "Linux File-Stor" ni es USB: es lo unico que se cambia en los scripts
foreach ($f in Get-ChildItem "$k\scripts\*.ps1") { $t = [IO.File]::ReadAllText($f.FullName); $n = $t.Replace('*Linux File-Stor*', '*Virtual Disk*').Replace("`$_.BusType -eq 'USB' -and", ''); if ($n -ne $t) { [IO.File]::WriteAllText($f.FullName, $n, (New-Object Text.UTF8Encoding $true)) } }

Add-Type -TypeDefinition @'
using System; using System.IO; using System.Text; using System.Collections.Generic;
public class Tabla {
  static uint[] T; static uint Crc(byte[] b, int l) { if (T == null) { T = new uint[256]; for (uint i = 0; i < 256; i++) { uint c = i; for (int k = 0; k < 8; k++) c = (c & 1) != 0 ? (0xEDB88320u ^ (c >> 1)) : (c >> 1); T[i] = c; } } uint r = ~0u; for (int i = 0; i < l; i++) r = T[(r ^ b[i]) & 255] ^ (r >> 8); return ~r; }
  const long N = 122142720;
  static FileStream Abre(string p, bool w) { return new FileStream(p, FileMode.Open, w ? FileAccess.ReadWrite : FileAccess.Read, FileShare.ReadWrite, 1); }
  static void W(FileStream f, long lba, byte[] b) { f.Seek(lba * 512, SeekOrigin.Begin); f.Write(b, 0, b.Length); }
  static byte[] R(FileStream f, long lba, int n) { byte[] b = new byte[n]; f.Seek(lba * 512, SeekOrigin.Begin); int g = 0; while (g < n) { int x = f.Read(b, g, n - g); if (x <= 0) break; g += x; } return b; }
  static byte[] Marca(string nom, long l) { byte[] b = new byte[512]; Encoding.ASCII.GetBytes("MARCA " + nom + " " + l).CopyTo(b, 0); return b; }
  static List<string[]> Lee(string t) { var r = new List<string[]>(); foreach (string l in File.ReadAllLines(t)) if (l[0] != '#') r.Add(l.Split(' ')); return r; }
  public static void Pone(string disco, string tabla, bool marcas) {
    byte[] e = new byte[84 * 128]; var L = Lee(tabla);
    foreach (var c in L) { int o = (int.Parse(c[0]) - 1) * 128; byte[] g = new Guid(c[4]).ToByteArray(); g.CopyTo(e, o); g.CopyTo(e, o + 16); BitConverter.GetBytes(long.Parse(c[2])).CopyTo(e, o + 32); BitConverter.GetBytes(long.Parse(c[3])).CopyTo(e, o + 40); Encoding.Unicode.GetBytes(c[1]).CopyTo(e, o + 56); }
    byte[] dg = Guid.NewGuid().ToByteArray(), mbr = new byte[512]; mbr[446 + 4] = 0xEE; mbr[446 + 8] = 1; BitConverter.GetBytes((uint)(N - 1)).CopyTo(mbr, 446 + 12); mbr[510] = 0x55; mbr[511] = 0xAA;
    using (var f = Abre(disco, true)) { for (int q = 0; q < 2; q++) { byte[] h = new byte[512]; Encoding.ASCII.GetBytes("EFI PART").CopyTo(h, 0); BitConverter.GetBytes(0x10000).CopyTo(h, 8); BitConverter.GetBytes(92).CopyTo(h, 12);
        BitConverter.GetBytes(q == 0 ? 1L : N - 1).CopyTo(h, 24); BitConverter.GetBytes(q == 0 ? N - 1 : 1L).CopyTo(h, 32); BitConverter.GetBytes(34L).CopyTo(h, 40); BitConverter.GetBytes(N - 34).CopyTo(h, 48); dg.CopyTo(h, 56);
        BitConverter.GetBytes(q == 0 ? 2L : N - 33).CopyTo(h, 72); BitConverter.GetBytes(84).CopyTo(h, 80); BitConverter.GetBytes(128).CopyTo(h, 84); BitConverter.GetBytes(Crc(e, e.Length)).CopyTo(h, 88); BitConverter.GetBytes(Crc(h, 92)).CopyTo(h, 16);
        W(f, q == 0 ? 2 : N - 33, e); W(f, q == 0 ? 1 : N - 1, h); }
      W(f, 0, mbr);
      if (marcas) foreach (var c in L) { long i = long.Parse(c[2]), u = long.Parse(c[3]), m = (i + u) / 2; foreach (long x in new long[] { i, m, u }) W(f, x, Marca(c[1], x)); } f.Flush(true); } }
  public static string Ve(string disco) { var s = new StringBuilder(); using (var f = Abre(disco, false)) for (int q = 0; q < 2; q++) { byte[] h = R(f, q == 0 ? 1 : N - 1, 512); long ent = BitConverter.ToInt64(h, 72); int n = BitConverter.ToInt32(h, 80); uint c = BitConverter.ToUInt32(h, 88);
      s.Append((q == 0 ? "  principal" : "  copia") + ": tabla=" + ent + " n=" + n + " usable=" + BitConverter.ToInt64(h, 40) + "-" + BitConverter.ToInt64(h, 48) + " |");
      foreach (long e in new long[] { q == 0 ? 2 : N - 33, ent }) { byte[] t = R(f, e, (n * 128 + 511) / 512 * 512); int us = 0, rep = 0; var v = new HashSet<string>(); for (int i = 0; i < n; i++) { byte[] g = new byte[16]; Array.Copy(t, i * 128, g, 0, 16); if (new Guid(g) == Guid.Empty) continue; us++; Array.Copy(t, i * 128 + 16, g, 0, 16); if (!v.Add(new Guid(g).ToString())) rep++; } s.Append(" en " + e + ": usadas=" + us + " repetidas=" + rep + " crc=" + (Crc(t, n * 128) == c)); } s.AppendLine(); } return s.ToString(); }
  // "" si todo esta bien
  public static string Mira(string disco, string tabla, string t76, string t80) {
    var s = new StringBuilder(); var L = Lee(tabla);
    using (var f = Abre(disco, false)) { byte[][] ts = new byte[2][];
      for (int q = 0; q < 2; q++) { byte[] h = R(f, q == 0 ? 1 : N - 1, 512); if (Encoding.ASCII.GetString(h, 0, 8) != "EFI PART") { s.AppendLine("sin cabecera " + q); return s.ToString(); }
        long ent = BitConverter.ToInt64(h, 72); int n = BitConverter.ToInt32(h, 80); uint ch = BitConverter.ToUInt32(h, 16); byte[] hh = (byte[])h.Clone(); BitConverter.GetBytes(0).CopyTo(hh, 16);
        if (Crc(hh, 92) != ch) s.AppendLine("CRC de cabecera " + q + " malo");
        byte[] e = R(f, ent, (n * 128 + 511) / 512 * 512); if (Crc(e, n * 128) != BitConverter.ToUInt32(h, 88)) s.AppendLine("CRC de tabla " + q + " malo"); ts[q] = e;
        Console.WriteLine("  cabecera " + q + ": tabla en " + ent + ", entradas " + n);
        var v = new HashSet<string>(); int rep = 0;
        foreach (var c in L) { int o = (int.Parse(c[0]) - 1) * 128; byte[] g = new byte[16]; Array.Copy(e, o, g, 0, 16); string ty = new Guid(g).ToString(); Array.Copy(e, o + 16, g, 0, 16); if (!v.Add(new Guid(g).ToString())) rep++;
          string esp = c[0] == "76" ? t76 : c[0] == "80" ? t80 : c[4];
          if (ty != esp) s.AppendLine("tabla " + q + ", particion " + c[0] + ": tipo " + ty + ", se esperaba " + esp);
          if (BitConverter.ToInt64(e, o + 32) != long.Parse(c[2]) || BitConverter.ToInt64(e, o + 40) != long.Parse(c[3])) s.AppendLine("particion " + c[0] + " movida");
          if (Encoding.Unicode.GetString(e, o + 56, 72).TrimEnd('\0') != c[1]) s.AppendLine("particion " + c[0] + " sin su nombre"); }
        if (rep > 0) s.AppendLine("tabla " + q + ": " + rep + " GUID repetidos"); }
      foreach (var c in L) { if (c[0] == "76" || c[0] == "80") continue; long i = long.Parse(c[2]), u = long.Parse(c[3]); foreach (long x in new long[] { i, (i + u) / 2, u }) { byte[] a = R(f, x, 512), m = Marca(c[1], x); for (int j = 0; j < 512; j++) if (a[j] != m[j]) { s.AppendLine("TOCADA la particion " + c[0] + " " + c[1] + ", sector " + x); break; } } } }
    return s.ToString(); }
}
'@
$t = "$k\tabla.txt"; $datos = 'ebd0a0a2-b9e5-4433-87c0-68b6b72699c7'; $tesp = 'c12a7328-f81f-11d2-ba4b-00a0c93ec93b'; $v = "$env:RUNNER_TEMP\tablet.vhdx"; $mal = 0
function DP([string]$S) { Set-Content "$k\dp.txt" $S -Encoding ascii; & diskpart.exe /s "$k\dp.txt" | Out-Host }
function Quita { DP "select vdisk file=`"$v`"`r`ndetach vdisk" }
function Pon { DP "select vdisk file=`"$v`"`r`nattach vdisk"; Start-Sleep 4; $script:n = (Get-Disk | Where-Object FriendlyName -like '*Virtual Disk*' | Where-Object Size -eq (122142720 * 512) | Select-Object -First 1).Number; if ($null -eq $script:n) { Get-Disk | Out-Host; throw 'no se ve el disco virtual' }; $script:r = "\\.\PhysicalDrive$($script:n)" }
function Ve([string]$Q, [string]$A, [string]$B) { $x = [Tabla]::Mira($r, $t, $A, $B); if ($x) { Write-Host "MAL  $Q`n$x"; $script:mal++ } else { Write-Host "BIEN $Q" } }
function Estado { Get-Disk -Number $n | Format-List FriendlyName, PartitionStyle, IsOffline, OfflineReason, OperationalStatus, NumberOfPartitions | Out-Host }
function Instala { $p = "$k\sal.txt"; & powershell.exe -NoProfile -ExecutionPolicy Bypass -File "$k\scripts\instalador-tareas.ps1" -Tarea instalar -Uefi $uefi -Confirmado BORRAR *>&1 | Tee-Object $p | Out-Host; $c = $LASTEXITCODE; if ($c -or (Get-Content $p -Raw) -notmatch 'LISTO') { Write-Host "MAL  instalar (codigo $c)"; $script:mal++ } }
$ErrorActionPreference = 'Continue'


function E([string]$q) { Write-Host "--- $q"; Write-Host ([Tabla]::Ve($r)) }
foreach ($fijo in $false, $true) {
Write-Host "===== repetidos corregidos de antemano: $fijo"
DP "create vdisk file=`"$v`" maximum=59640 type=expandable"
Pon; Set-Disk -Number $n -IsOffline $true -EA 0; Set-Disk -Number $n -IsReadOnly $false -EA 0
[Tabla]::Pone($r, $t, $true); E 'recien puesta'
if ($fijo) { $x = [IO.File]::ReadAllText("$k\scripts\montar-tablet.ps1"); $a = $x.IndexOf("Add-Type -TypeDefinition @'"); $b = $x.IndexOf("`n'@", $a) + 3; Invoke-Expression $x.Substring($a, $b - $a); [GptTool]::SetTypes($r, 512, @(76, 80), ([Guid]$datos).ToByteArray()) | Out-Host; E 'corregida' }
Quita; Pon; E 'conectada'; Start-Sleep 5; E 'cinco segundos despues'
Set-Disk -Number $n -IsOffline $true; E 'offline'
Set-Disk -Number $n -IsOffline $false; Start-Sleep 3; E 'online'
Update-Disk -Number $n; E 'update'
if ($fijo) { $p = Get-Partition -DiskNumber $n -PartitionNumber 76; $p | Get-Volume | Out-Host; $p | Format-Volume -FileSystem FAT32 -NewFileSystemLabel ESP -Confirm:$false -Force | Out-Host; E 'formateada'; $p | Add-PartitionAccessPath -AssignDriveLetter; E 'letra'
 Set-Partition -DiskNumber $n -PartitionNumber 76 -IsHidden $true -EA 0; E 'atributo' }
Quita; Pon; E 'reconectada'; Quita; Remove-Item $v
}
