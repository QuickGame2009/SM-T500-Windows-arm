/*
 * t500-dispositivos.asl - tabla SSDT "T500DEV" (20-dic): los dispositivos de los drivers propios del SM-T500,
 * para que Windows los encuentre y les instale el driver solo (antes eran dispositivos raiz ROOT\... creados
 * con T500Instalar).  No llevan recursos: cada driver mapea el hardware que usa (SPMI, GCC, TLMM...).
 *   SMTA0001  T500Pmic        bateria, carga, USB-C, botones, hora
 *   SMTA0002  T500Plataforma  gobernador de la CPU y brillo
 *   SMTA0003  T500UsbC        conector USB-C (UcmCx)
 * Compilar:  iasl -p T500Dev acpi/t500-dispositivos.asl  (el .aml va en overlay/.../gta4lwifi/T500Dev.aml)
 */
DefinitionBlock ("T500Dev.aml", "SSDT", 2, "SAMSNG", "T500DEV", 1)
{
    Scope (\_SB)
    {
        Device (TPMI)
        {
            Name (_HID, "SMTA0001")
            Name (_UID, 0)
            Name (_DDN, "PMIC del SM-T500")
            Method (_STA, 0, NotSerialized) { Return (0x0F) }
        }

        Device (TPLA)
        {
            Name (_HID, "SMTA0002")
            Name (_UID, 0)
            Name (_DDN, "Plataforma del SM-T500")
            Method (_STA, 0, NotSerialized) { Return (0x0F) }
        }

        Device (TUSC)
        {
            Name (_HID, "SMTA0003")
            Name (_UID, 0)
            Name (_DDN, "Conector USB-C del SM-T500")
            Method (_STA, 0, NotSerialized) { Return (0x0F) }
        }
    }
}
