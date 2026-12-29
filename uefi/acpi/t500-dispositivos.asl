/*
 * t500-dispositivos.asl - tabla SSDT "T500DEV" (20-dic): los dispositivos de los drivers propios del SM-T500,
 * para que Windows los encuentre y les instale el driver solo (antes eran dispositivos raiz ROOT\... creados
 * con T500Instalar).  Casi ninguno lleva recursos: cada driver mapea el hardware que usa (SPMI, GCC, TLMM...).
 *   SMTA0001  T500Pmic        bateria, carga, USB-C, botones, hora
 *   SMTA0002  T500Plataforma  gobernador de la CPU y brillo
 *   SMTA0003  T500UsbC        conector USB-C (UcmCx)
 *   SMTA0004  T500Rpm         alimentaciones por el RPM (para T500Bt y T500Sd)
 *   SMTA0005  T500Bt          Bluetooth
 *   SMTA0007  T500Display     pantalla (DPU 6.3): este si lleva recursos, los registros y la interrupcion del refresco
 *   SMTA0008  T500Dsp         ADSP: sonido y sensores
 *   SMTA0009  T500Audio       tarjeta de sonido (usa T500Dsp)
 *   SMTA0010  T500Wifi        Wi-Fi
 *   SMTA0011  T500Venus       video por hardware
 *             (29-dic; sin recursos: las interrupciones, cuando los drivers las usen)
 *   T5000610  T500Gpu         GPU Adreno 610, con sus registros y su interrupcion (nombre elegido por abujcec)
 *   (SMTA0006, T500Sd, la ranura microSD, va en t500-microsd.asl)
 * Compilar:  iasl -p T500Dev uefi/acpi/t500-dispositivos.asl  (el .aml va en uefi/overlay/.../gta4lwifi/T500Dev.aml)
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

        Device (TRPM)
        {
            Name (_HID, "SMTA0004")
            Name (_UID, 0)
            Name (_DDN, "Alimentaciones (RPM) del SM-T500")
            Method (_STA, 0, NotSerialized) { Return (0x0F) }
        }

        Device (TBLU)
        {
            Name (_HID, "SMTA0005")
            Name (_UID, 0)
            Name (_DDN, "Bluetooth del SM-T500")
            Method (_STA, 0, NotSerialized) { Return (0x0F) }
        }

        // MDSS del DTB de Android: registros 0x05E00000-0x05E8F030, interrupcion SPI 186 = GSIV 218
        Device (TDIS)
        {
            Name (_HID, "SMTA0007")
            Name (_UID, 0)
            Name (_DDN, "Pantalla del SM-T500")
            Name (_CCA, 0)
            Name (_CRS, ResourceTemplate ()
            {
                Memory32Fixed (ReadWrite, 0x05E00000, 0x00090000)
                Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive, ,, ) { 218 }
            })
            Method (_STA, 0, NotSerialized) { Return (0x0F) }
        }

        Device (TDSP)
        {
            Name (_HID, "SMTA0008")
            Name (_UID, 0)
            Name (_DDN, "ADSP del SM-T500")
            Method (_STA, 0, NotSerialized) { Return (0x0F) }
        }

        Device (TAUD)
        {
            Name (_HID, "SMTA0009")
            Name (_UID, 0)
            Name (_DDN, "Sonido del SM-T500")
            Method (_STA, 0, NotSerialized) { Return (0x0F) }
        }

        Device (TWIF)
        {
            Name (_HID, "SMTA0010")
            Name (_UID, 0)
            Name (_DDN, "Wi-Fi del SM-T500")
            Method (_STA, 0, NotSerialized) { Return (0x0F) }
        }

        Device (TVEN)
        {
            Name (_HID, "SMTA0011")
            Name (_UID, 0)
            Name (_DDN, "Venus del SM-T500")
            Method (_STA, 0, NotSerialized) { Return (0x0F) }
        }

        // GPU del DTB de Android: nucleo, controlador de relojes y SMMU propio; interrupcion SPI 177 = GSIV 209
        Device (TGPU)
        {
            Name (_HID, "T5000610")
            Name (_UID, 0)
            Name (_DDN, "GPU Adreno 610 del SM-T500")
            Name (_CCA, 0)
            Name (_CRS, ResourceTemplate ()
            {
                Memory32Fixed (ReadWrite, 0x05900000, 0x00090000)
                Memory32Fixed (ReadWrite, 0x05990000, 0x00009000)
                Memory32Fixed (ReadWrite, 0x059A0000, 0x00010000)
                Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive, ,, ) { 209 }
            })
            Method (_STA, 0, NotSerialized) { Return (0x0F) }
        }
    }
}
