# UEFI images for the Galaxy Tab A7 Wi-Fi (SM-T500, gta4lwifi)

| File | What it is |
|---|---|
| `Mu-gta4lwifi-RELEASE-memdtb-xhci-tactil.img` | Known-good UEFI: Mu-Silicium gta4lwifi RELEASE build from 3 Nov 2026 (GitHub Actions run 41670087534, `rtc=dia1`, `xhci=si`), patched with `tools/parchear-uefi.py --tactil` (memory map from the DTB, RTC fix, XHCI on, ACPI node TSC1 for the touchscreen). No debug text on screen. |

SHA256 `fe7fdfc4b196e3b233ff98f337789734f5a6f8c00e2b84f4f371f2f56e05a244`

Flash from TWRP (back up `boot` first):

```
adb push Mu-gta4lwifi-RELEASE-memdtb-xhci-tactil.img /tmp/uefi.img
adb shell "dd if=/tmp/uefi.img of=/dev/block/by-name/boot bs=1048576 && sync"
```

Optional extras on top of it: `tools/tactil-irq.py` (real touch interrupt, needs the current HimaxSpiTouch) and
`tools/zona-termica.py` (CPU thermal zone).  Note: UEFI images built from the current upstream sources hang
right after bootmgfw on this tablet.
