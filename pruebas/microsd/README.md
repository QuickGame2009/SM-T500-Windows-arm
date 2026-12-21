# microSD test (SM-T500) — for testers with a working card reader

The SD controller (SDC2) already shows up in Windows with this UEFI, but we don't know yet whether the card gets
power. The developer's own tablet has a broken reader, so this needs someone else to test it.

## Files
- `Mu-gta4lwifi-SM-T500-microsd-prueba.img` — UEFI with the SDC2 node in ACPI (`QCOM24BF`, `_UID 1`, removable).
  Includes everything from the current UEFI (charging screen, ACPI devices for the drivers).
  SHA256 `2488bdd1de696e6ac28f92721b7627bd273a994e176fe392452a1a4fa952741b`
- `SM-T500-drivers-microsd-prueba.zip` — current drivers; `T500Pmic` has a read-only microSD diagnostic.
  SHA256 `1321e042b0c7afb851fa9e6553e115fdfc0cfc4a6e075cd38260037d452ffbb9`

## Steps
1. Flash the UEFI from TWRP (keep your current `boot` image to go back):
   ```
   adb push Mu-gta4lwifi-SM-T500-microsd-prueba.img /tmp/uefi.img
   adb shell "dd if=/tmp/uefi.img of=/dev/block/by-name/boot bs=1048576 && sync"
   ```
2. Update `T500Pmic.sys` from the zip (copy it over the one in
   `C:\Windows\System32\DriverStore\FileRepository\t500pmic.inf_arm64_*\` in mass-storage mode, or reinstall
   with `pnputil /add-driver T500Pmic.inf /install`).
3. Turn on the diagnostic (admin CMD), with a microSD card inserted, and reboot:
   ```
   reg add HKLM\SYSTEM\CurrentControlSet\Services\T500Pmic\Parameters /v Log /t REG_DWORD /d 1 /f
   reg add HKLM\SYSTEM\CurrentControlSet\Services\T500Pmic\Parameters /v SdDiag /t REG_DWORD /d 1 /f
   ```
4. After boot, wait 1 minute and send:
   - `findstr /c:"SD:" C:\Windows\T500Pmic.log`
   - a screenshot of Device Manager → "SD host adapters" (and "Disk drives"), and whether the card appears in Explorer;
   - the same `findstr` after removing and re-inserting the card.
5. Only if the tablet is stable after that: also add `SdDiagHc = 1` (same key) and reboot. It reads the SD
   controller's "card present" register. If the controller has no clock this read could freeze the tablet;
   in that case hold power to reboot and set it back to 0.

To go back: flash the normal UEFI from the release (or your previous `boot` image).
