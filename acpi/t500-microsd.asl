/*
 * t500-microsd.asl - tabla SSDT "T500SD" (20-dic, EXPERIMENTAL): la ranura microSD (SDC2) con la misma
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
