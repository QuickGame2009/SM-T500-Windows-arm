/*
 * t500-microsd.asl - tabla SSDT "T500SD" (20-dic; funciona desde el 22-dic): la ranura microSD (SDC2) con la misma
 * controladora que el eMMC (QCOM24BF, como SDC1).  Datos del DTB de Android (bengal): SDHC2 en 0x04784000,
 * interrupciones hc 382 / pwr 385 (GSIV), deteccion de tarjeta por GPIO 88 (aqui sin GPIO: no hay
 * controlador TLMM en el ACPI).  Ojo: la tarjeta necesita su alimentacion (LDO del PMIC) y los relojes de
 * SDC2; si la UEFI no los enciende, el driver puede no ver la tarjeta.  Solo va en la UEFI compilada con
 * microsd = si.
 */
DefinitionBlock ("T500Sd.aml", "SSDT", 2, "SAMSNG", "T500SD", 1)
{
    External (\_SB.PSUB, StrObj)

    Scope (\_SB)
    {
        Device (SDC2)
        {
            Name (_HID, "QCOM24BF")
            Name (_CID, "ACPIQCOM24BF")
            Name (_UID, 1)
            Name (_CCA, 0)

            Name (_CRS, ResourceTemplate ()
            {
                Memory32Fixed (ReadWrite, 0x04784000, 0x00002000)
                Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive, ,, ) { 382 }
            })

            /* La ranura solo existe para Windows con la bandeja dentro (GPIO 88 = 1) y la corriente dada por T500Bt,
             * que pone los pines sdc2 en modo activo (3 bits bajos del registro = 7, datos a 16 mA) al encenderla y
             * en reposo al apagarla.  Asi, al sacar la bandeja y volver a buscar hardware, Windows ve que el
             * dispositivo ya no esta y suelta el disco, como con un pendrive. */
            OperationRegion (PADS, SystemMemory, 0x00973000, 0x04)
            Field (PADS, DWordAcc, NoLock, Preserve) { PDRV, 3 }
            OperationRegion (BAND, SystemMemory, 0x00D58004, 0x04)
            Field (BAND, DWordAcc, NoLock, Preserve) { DENT, 1 }

            Method (_STA, 0, NotSerialized)
            {
                If (LAnd (LEqual (PDRV, 7), LEqual (DENT, 1))) { Return (0x0F) }
                Return (0x00)
            }

            Method (_DIS, 0, NotSerialized) {}
            Method (_SUB, 0, NotSerialized) { Return (\_SB.PSUB) }

            Device (SDCD)
            {
                Name (_ADR, 8)
                /* 22-dic: fijo.  PRESENT_STATE nunca dice "tarjeta dentro" (el aviso va por el GPIO 88, que aqui no
                 * se usa), asi que Windows no la veria como extraible. */
                Name (_RMV, 0)
            }
        }
    }
}
