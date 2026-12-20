# UEFI images and drivers for the Galaxy Tab A7 Wi-Fi (SM-T500, gta4lwifi)

Full install guide (Spanish, with an English quick start): [../docs/TUTORIAL.md](../docs/TUTORIAL.md).

| File | What it is |
|---|---|
| `Mu-gta4lwifi-SM-T500-2026-12-20.img` | **Current UEFI** (main, run 50628435232). Everything in 2026-12-19 plus: ACPI devices `SMTA0001-3` so Windows installs T500Pmic, T500Plataforma and T500UsbC by itself (no more root devices), CPU clusters at mid speed while Windows boots, panel put to sleep on the charging screen, fast charging on the charging screen (USB-C 3 A), no shutdown when unplugging after a reboot from TWRP. |
| `Mu-gta4lwifi-SM-T500-2026-12-20-microsd-experimental.img` | Same + **EXPERIMENTAL** microSD slot (SDC2) in ACPI (run 50628442058). Untested: the card may not be powered/clocked by the UEFI. |
| `SM-T500-drivers-2026-12-20.zip` | **Current drivers**: same set as below, with the CPU modes (CpuModo 0-4), USB-C moisture/no-charge retries and the ACPI ids `SMTA0001-3`. |
| `Mu-gta4lwifi-SM-T500-2026-12-19.img` | Previous UEFI, built from source (main, GitHub Actions run 50390198188). Memory map of the SM-T500, touchscreen node TSC1 with its interrupt (GSIV 259), CPU thermal zone TZ0, and the off-mode charging screen (if the tablet is powered on by plugging the charger: battery %, mV, mA, charge speed and time left; hold power 1 s to boot Windows, unplug to power off). |
| `SM-T500-drivers-2026-12-19.zip` | Windows drivers (ARM64, test-signed): HimaxSpiTouch (touch), T500Pmic (battery, fast charging, Type-C, buttons, RTC), T500Plataforma (CPU governor, panel brightness), T500Pep (PEP), T500UsbC (USB-C connector). See `LEEME.txt` inside. |
| `Mu-gta4lwifi-RELEASE-memdtb-xhci-tactil.img` | Older UEFI from 3 Nov 2026 (run 41670087534) patched with `tools/parchear-uefi.py --tactil`. Kept for reference. |

SHA256:
- `Mu-gta4lwifi-SM-T500-2026-12-20.img` `f7b3f42bfd7bd64d155340c740f821e7418e3ca84b46f4ad1971ac84e1f3f883`
- `Mu-gta4lwifi-SM-T500-2026-12-20-microsd-experimental.img` `8028072b6a23a11da4a2a1aa631ee94bae7a0257cb52fdb726699f8093dfda29`
- `Mu-gta4lwifi-SM-T500-2026-12-19.img` `33491f38c42b15237f5b265b4f5205d8b484b056624fcfde16d018f1902e87cc`
- `Mu-gta4lwifi-RELEASE-memdtb-xhci-tactil.img` `fe7fdfc4b196e3b233ff98f337789734f5a6f8c00e2b84f4f371f2f56e05a244`

Flash from TWRP (back up `boot` first):

```
adb push Mu-gta4lwifi-SM-T500-2026-12-20.img /tmp/uefi.img
adb shell "dd if=/tmp/uefi.img of=/dev/block/by-name/boot bs=1048576 && sync"
```

Building the UEFI yourself: `.github/workflows/build-uefi.yml` (`lpi=none`). Images built from upstream sources
without this repo's overlay hang right after bootmgfw: the ACPI tables FILE_GUID in upstream gta4lwifi
`AcpiTables.inf` is not `gEfiAcpiTableStorageGuid`, so Windows starts without ACPI.
