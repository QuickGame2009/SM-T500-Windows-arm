/*
 * Velocidad de los nucleos gestionada por Windows (ACPI CPPC, _CPC + _PSD).
 * El registro "Desired Performance" de cada nucleo es directamente el PERF_STATE de qcom,cpufreq-hw
 * (dominio 0 Silver CPU0-3: 0x0F521920, dominio 1 Gold CPU4-7: 0x0F523920): Windows escribe el
 * escalon de la tabla (0 = 300 MHz ... 7 Silver 1804 MHz / 8 Gold 2016 MHz) y el hardware cambia
 * la frecuencia.  Las unidades de rendimiento son escalones de esa tabla.
 * Contadores de referencia y entregado: el QTimer (CNTPCT del marco 0x0F121000, 19,2 MHz); al ser el
 * mismo, Windows ve siempre rendimiento entregado = referencia (no hay contador de ciclos de 64 bits).
 * 19-dic: Windows rechazaba la tabla (Kernel-Processor-Power 54, "problema de firmware"): el registro
 * "Performance Limited" es OBLIGATORIO en la especificacion y estaba vacio.  Ahora apunta a una palabra
 * de memoria reservada que no usa nadie (zona SS Plog Ramoops del mapa de memoria, 0x713FF000 + 4*cpu).
 * Con esto activo hay que apagar el gobernador de T500Plataforma (Parameters\CpuGov = 0) y dejar el PEP
 * sin aceptar procesadores (T500Pep\Parameters\Modo = 1).
 */
DefinitionBlock ("CPC.aml", "SSDT", 2, "SAMSNG", "T500CPC", 1)
{
    External (\_SB.CPU0, DeviceObj)
    External (\_SB.CPU1, DeviceObj)
    External (\_SB.CPU2, DeviceObj)
    External (\_SB.CPU3, DeviceObj)
    External (\_SB.CPU4, DeviceObj)
    External (\_SB.CPU5, DeviceObj)
    External (\_SB.CPU6, DeviceObj)
    External (\_SB.CPU7, DeviceObj)

    Scope (\_SB)
    {
        // _OSC de plataforma: se concede solo CPPC (bit 5) y CPPC2 (bit 6).
        Method (_OSC, 4, Serialized)
        {
            CreateDWordField (Arg3, 0, STS0)
            CreateDWordField (Arg3, 4, CAP0)
            If ((Arg0 == ToUUID ("0811b06e-4a27-44f9-8d60-3cbbc22e7b48")))
            {
                If ((Arg1 != One)) { STS0 |= 0x0A }
                CAP0 &= 0x60
            }
            Else
            {
                STS0 |= 0x06
            }
            Return (Arg3)
        }
    }

    Scope (\_SB.CPU0)
    {
        Name (_PSD, Package () { Package () { 5, 0, 0, 0xFD, 4 } })
        Name (_CPC, Package ()
        {
            23, 3,
            7, 7, 0, 0,                                                  // mas alto, nominal, minimo no lineal, minimo
            ResourceTemplate () { Register (SystemMemory, 0, 0, 0, 0) },           // garantizado (no)
            ResourceTemplate () { Register (SystemMemory, 32, 0, 0x0F521920, 3) }, // deseado = PERF_STATE
            ResourceTemplate () { Register (SystemMemory, 0, 0, 0, 0) },           // minimo (no)
            ResourceTemplate () { Register (SystemMemory, 0, 0, 0, 0) },           // maximo (no)
            ResourceTemplate () { Register (SystemMemory, 0, 0, 0, 0) },           // tolerancia (no)
            ResourceTemplate () { Register (SystemMemory, 0, 0, 0, 0) },           // ventana (no)
            0,                                                                 // vuelta de contadores
            ResourceTemplate () { Register (SystemMemory, 64, 0, 0x0F121000, 4) }, // contador de referencia
            ResourceTemplate () { Register (SystemMemory, 64, 0, 0x0F121000, 4) }, // contador entregado
            ResourceTemplate () { Register (SystemMemory, 32, 0, 0x713FF000, 3) }, // limitado: palabra libre de la zona reservada SS Plog Ramoops
            ResourceTemplate () { Register (SystemMemory, 0, 0, 0, 0) },           // habilitar CPPC (no)
            0,                                                                 // seleccion autonoma: no
            ResourceTemplate () { Register (SystemMemory, 0, 0, 0, 0) },           // ventana autonoma (no)
            ResourceTemplate () { Register (SystemMemory, 0, 0, 0, 0) },           // EPP (no)
            7,                                                                 // rendimiento de referencia
            300, 1804                                                          // frecuencia minima y nominal (MHz)
        })
    }

    Scope (\_SB.CPU1)
    {
        Name (_PSD, Package () { Package () { 5, 0, 0, 0xFD, 4 } })
        Name (_CPC, Package ()
        {
            23, 3,
            7, 7, 0, 0,                                                  // mas alto, nominal, minimo no lineal, minimo
            ResourceTemplate () { Register (SystemMemory, 0, 0, 0, 0) },           // garantizado (no)
            ResourceTemplate () { Register (SystemMemory, 32, 0, 0x0F521920, 3) }, // deseado = PERF_STATE
            ResourceTemplate () { Register (SystemMemory, 0, 0, 0, 0) },           // minimo (no)
            ResourceTemplate () { Register (SystemMemory, 0, 0, 0, 0) },           // maximo (no)
            ResourceTemplate () { Register (SystemMemory, 0, 0, 0, 0) },           // tolerancia (no)
            ResourceTemplate () { Register (SystemMemory, 0, 0, 0, 0) },           // ventana (no)
            0,                                                                 // vuelta de contadores
            ResourceTemplate () { Register (SystemMemory, 64, 0, 0x0F121000, 4) }, // contador de referencia
            ResourceTemplate () { Register (SystemMemory, 64, 0, 0x0F121000, 4) }, // contador entregado
            ResourceTemplate () { Register (SystemMemory, 32, 0, 0x713FF004, 3) }, // limitado: palabra libre de la zona reservada SS Plog Ramoops
            ResourceTemplate () { Register (SystemMemory, 0, 0, 0, 0) },           // habilitar CPPC (no)
            0,                                                                 // seleccion autonoma: no
            ResourceTemplate () { Register (SystemMemory, 0, 0, 0, 0) },           // ventana autonoma (no)
            ResourceTemplate () { Register (SystemMemory, 0, 0, 0, 0) },           // EPP (no)
            7,                                                                 // rendimiento de referencia
            300, 1804                                                          // frecuencia minima y nominal (MHz)
        })
    }

    Scope (\_SB.CPU2)
    {
        Name (_PSD, Package () { Package () { 5, 0, 0, 0xFD, 4 } })
        Name (_CPC, Package ()
        {
            23, 3,
            7, 7, 0, 0,                                                  // mas alto, nominal, minimo no lineal, minimo
            ResourceTemplate () { Register (SystemMemory, 0, 0, 0, 0) },           // garantizado (no)
            ResourceTemplate () { Register (SystemMemory, 32, 0, 0x0F521920, 3) }, // deseado = PERF_STATE
            ResourceTemplate () { Register (SystemMemory, 0, 0, 0, 0) },           // minimo (no)
            ResourceTemplate () { Register (SystemMemory, 0, 0, 0, 0) },           // maximo (no)
            ResourceTemplate () { Register (SystemMemory, 0, 0, 0, 0) },           // tolerancia (no)
            ResourceTemplate () { Register (SystemMemory, 0, 0, 0, 0) },           // ventana (no)
            0,                                                                 // vuelta de contadores
            ResourceTemplate () { Register (SystemMemory, 64, 0, 0x0F121000, 4) }, // contador de referencia
            ResourceTemplate () { Register (SystemMemory, 64, 0, 0x0F121000, 4) }, // contador entregado
            ResourceTemplate () { Register (SystemMemory, 32, 0, 0x713FF008, 3) }, // limitado: palabra libre de la zona reservada SS Plog Ramoops
            ResourceTemplate () { Register (SystemMemory, 0, 0, 0, 0) },           // habilitar CPPC (no)
            0,                                                                 // seleccion autonoma: no
            ResourceTemplate () { Register (SystemMemory, 0, 0, 0, 0) },           // ventana autonoma (no)
            ResourceTemplate () { Register (SystemMemory, 0, 0, 0, 0) },           // EPP (no)
            7,                                                                 // rendimiento de referencia
            300, 1804                                                          // frecuencia minima y nominal (MHz)
        })
    }

    Scope (\_SB.CPU3)
    {
        Name (_PSD, Package () { Package () { 5, 0, 0, 0xFD, 4 } })
        Name (_CPC, Package ()
        {
            23, 3,
            7, 7, 0, 0,                                                  // mas alto, nominal, minimo no lineal, minimo
            ResourceTemplate () { Register (SystemMemory, 0, 0, 0, 0) },           // garantizado (no)
            ResourceTemplate () { Register (SystemMemory, 32, 0, 0x0F521920, 3) }, // deseado = PERF_STATE
            ResourceTemplate () { Register (SystemMemory, 0, 0, 0, 0) },           // minimo (no)
            ResourceTemplate () { Register (SystemMemory, 0, 0, 0, 0) },           // maximo (no)
            ResourceTemplate () { Register (SystemMemory, 0, 0, 0, 0) },           // tolerancia (no)
            ResourceTemplate () { Register (SystemMemory, 0, 0, 0, 0) },           // ventana (no)
            0,                                                                 // vuelta de contadores
            ResourceTemplate () { Register (SystemMemory, 64, 0, 0x0F121000, 4) }, // contador de referencia
            ResourceTemplate () { Register (SystemMemory, 64, 0, 0x0F121000, 4) }, // contador entregado
            ResourceTemplate () { Register (SystemMemory, 32, 0, 0x713FF00C, 3) }, // limitado: palabra libre de la zona reservada SS Plog Ramoops
            ResourceTemplate () { Register (SystemMemory, 0, 0, 0, 0) },           // habilitar CPPC (no)
            0,                                                                 // seleccion autonoma: no
            ResourceTemplate () { Register (SystemMemory, 0, 0, 0, 0) },           // ventana autonoma (no)
            ResourceTemplate () { Register (SystemMemory, 0, 0, 0, 0) },           // EPP (no)
            7,                                                                 // rendimiento de referencia
            300, 1804                                                          // frecuencia minima y nominal (MHz)
        })
    }

    Scope (\_SB.CPU4)
    {
        Name (_PSD, Package () { Package () { 5, 0, 1, 0xFD, 4 } })
        Name (_CPC, Package ()
        {
            23, 3,
            8, 8, 0, 0,                                                  // mas alto, nominal, minimo no lineal, minimo
            ResourceTemplate () { Register (SystemMemory, 0, 0, 0, 0) },           // garantizado (no)
            ResourceTemplate () { Register (SystemMemory, 32, 0, 0x0F523920, 3) }, // deseado = PERF_STATE
            ResourceTemplate () { Register (SystemMemory, 0, 0, 0, 0) },           // minimo (no)
            ResourceTemplate () { Register (SystemMemory, 0, 0, 0, 0) },           // maximo (no)
            ResourceTemplate () { Register (SystemMemory, 0, 0, 0, 0) },           // tolerancia (no)
            ResourceTemplate () { Register (SystemMemory, 0, 0, 0, 0) },           // ventana (no)
            0,                                                                 // vuelta de contadores
            ResourceTemplate () { Register (SystemMemory, 64, 0, 0x0F121000, 4) }, // contador de referencia
            ResourceTemplate () { Register (SystemMemory, 64, 0, 0x0F121000, 4) }, // contador entregado
            ResourceTemplate () { Register (SystemMemory, 32, 0, 0x713FF010, 3) }, // limitado: palabra libre de la zona reservada SS Plog Ramoops
            ResourceTemplate () { Register (SystemMemory, 0, 0, 0, 0) },           // habilitar CPPC (no)
            0,                                                                 // seleccion autonoma: no
            ResourceTemplate () { Register (SystemMemory, 0, 0, 0, 0) },           // ventana autonoma (no)
            ResourceTemplate () { Register (SystemMemory, 0, 0, 0, 0) },           // EPP (no)
            8,                                                                 // rendimiento de referencia
            300, 2016                                                          // frecuencia minima y nominal (MHz)
        })
    }

    Scope (\_SB.CPU5)
    {
        Name (_PSD, Package () { Package () { 5, 0, 1, 0xFD, 4 } })
        Name (_CPC, Package ()
        {
            23, 3,
            8, 8, 0, 0,                                                  // mas alto, nominal, minimo no lineal, minimo
            ResourceTemplate () { Register (SystemMemory, 0, 0, 0, 0) },           // garantizado (no)
            ResourceTemplate () { Register (SystemMemory, 32, 0, 0x0F523920, 3) }, // deseado = PERF_STATE
            ResourceTemplate () { Register (SystemMemory, 0, 0, 0, 0) },           // minimo (no)
            ResourceTemplate () { Register (SystemMemory, 0, 0, 0, 0) },           // maximo (no)
            ResourceTemplate () { Register (SystemMemory, 0, 0, 0, 0) },           // tolerancia (no)
            ResourceTemplate () { Register (SystemMemory, 0, 0, 0, 0) },           // ventana (no)
            0,                                                                 // vuelta de contadores
            ResourceTemplate () { Register (SystemMemory, 64, 0, 0x0F121000, 4) }, // contador de referencia
            ResourceTemplate () { Register (SystemMemory, 64, 0, 0x0F121000, 4) }, // contador entregado
            ResourceTemplate () { Register (SystemMemory, 32, 0, 0x713FF014, 3) }, // limitado: palabra libre de la zona reservada SS Plog Ramoops
            ResourceTemplate () { Register (SystemMemory, 0, 0, 0, 0) },           // habilitar CPPC (no)
            0,                                                                 // seleccion autonoma: no
            ResourceTemplate () { Register (SystemMemory, 0, 0, 0, 0) },           // ventana autonoma (no)
            ResourceTemplate () { Register (SystemMemory, 0, 0, 0, 0) },           // EPP (no)
            8,                                                                 // rendimiento de referencia
            300, 2016                                                          // frecuencia minima y nominal (MHz)
        })
    }

    Scope (\_SB.CPU6)
    {
        Name (_PSD, Package () { Package () { 5, 0, 1, 0xFD, 4 } })
        Name (_CPC, Package ()
        {
            23, 3,
            8, 8, 0, 0,                                                  // mas alto, nominal, minimo no lineal, minimo
            ResourceTemplate () { Register (SystemMemory, 0, 0, 0, 0) },           // garantizado (no)
            ResourceTemplate () { Register (SystemMemory, 32, 0, 0x0F523920, 3) }, // deseado = PERF_STATE
            ResourceTemplate () { Register (SystemMemory, 0, 0, 0, 0) },           // minimo (no)
            ResourceTemplate () { Register (SystemMemory, 0, 0, 0, 0) },           // maximo (no)
            ResourceTemplate () { Register (SystemMemory, 0, 0, 0, 0) },           // tolerancia (no)
            ResourceTemplate () { Register (SystemMemory, 0, 0, 0, 0) },           // ventana (no)
            0,                                                                 // vuelta de contadores
            ResourceTemplate () { Register (SystemMemory, 64, 0, 0x0F121000, 4) }, // contador de referencia
            ResourceTemplate () { Register (SystemMemory, 64, 0, 0x0F121000, 4) }, // contador entregado
            ResourceTemplate () { Register (SystemMemory, 32, 0, 0x713FF018, 3) }, // limitado: palabra libre de la zona reservada SS Plog Ramoops
            ResourceTemplate () { Register (SystemMemory, 0, 0, 0, 0) },           // habilitar CPPC (no)
            0,                                                                 // seleccion autonoma: no
            ResourceTemplate () { Register (SystemMemory, 0, 0, 0, 0) },           // ventana autonoma (no)
            ResourceTemplate () { Register (SystemMemory, 0, 0, 0, 0) },           // EPP (no)
            8,                                                                 // rendimiento de referencia
            300, 2016                                                          // frecuencia minima y nominal (MHz)
        })
    }

    Scope (\_SB.CPU7)
    {
        Name (_PSD, Package () { Package () { 5, 0, 1, 0xFD, 4 } })
        Name (_CPC, Package ()
        {
            23, 3,
            8, 8, 0, 0,                                                  // mas alto, nominal, minimo no lineal, minimo
            ResourceTemplate () { Register (SystemMemory, 0, 0, 0, 0) },           // garantizado (no)
            ResourceTemplate () { Register (SystemMemory, 32, 0, 0x0F523920, 3) }, // deseado = PERF_STATE
            ResourceTemplate () { Register (SystemMemory, 0, 0, 0, 0) },           // minimo (no)
            ResourceTemplate () { Register (SystemMemory, 0, 0, 0, 0) },           // maximo (no)
            ResourceTemplate () { Register (SystemMemory, 0, 0, 0, 0) },           // tolerancia (no)
            ResourceTemplate () { Register (SystemMemory, 0, 0, 0, 0) },           // ventana (no)
            0,                                                                 // vuelta de contadores
            ResourceTemplate () { Register (SystemMemory, 64, 0, 0x0F121000, 4) }, // contador de referencia
            ResourceTemplate () { Register (SystemMemory, 64, 0, 0x0F121000, 4) }, // contador entregado
            ResourceTemplate () { Register (SystemMemory, 32, 0, 0x713FF01C, 3) }, // limitado: palabra libre de la zona reservada SS Plog Ramoops
            ResourceTemplate () { Register (SystemMemory, 0, 0, 0, 0) },           // habilitar CPPC (no)
            0,                                                                 // seleccion autonoma: no
            ResourceTemplate () { Register (SystemMemory, 0, 0, 0, 0) },           // ventana autonoma (no)
            ResourceTemplate () { Register (SystemMemory, 0, 0, 0, 0) },           // EPP (no)
            8,                                                                 // rendimiento de referencia
            300, 2016                                                          // frecuencia minima y nominal (MHz)
        })
    }
}
