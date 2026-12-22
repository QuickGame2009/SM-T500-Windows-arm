/* ---------------- Prueba de la ranura microSD (22-dic-2026) ----------------
 * Se incluye desde bt.c, porque el canal con el RPM (GLINK) solo se puede abrir una vez por arranque.
 * MicroSd = 1 la hace UNA vez: se vuelve a poner a 0 antes de empezar, por si la tablet se cuelga.
 *   1. Alimentaciones del DT de Android: L7 1,256 V (io-bias), L22 2,96 V (tarjeta), L5 2,96 V (senales).
 *   2. Relojes de gcc-sm6115.c (AHB y APPS a 400 kHz) y pines sdc2 del TLMM.
 *   3. SDHCI v5 de Qualcomm (sdhci-msm.c) a mano, sin interrupciones: identifica la tarjeta y lee el sector 0.
 * MicroSd = 2 lo hace en CADA arranque y deja la tarjeta lista para el driver SD de Windows (SDC2 en el ACPI): le
 * quita a la controladora los modos de 1,8 V (UHS), porque nadie bajaria L5 a 1,8 V y la tarjeta recibiria 2,96 V.
 * Si esos modos no se pueden quitar, apaga la tarjeta en vez de dejarsela a Windows.
 * No escribe nunca en la tarjeta.  Si no hay tarjeta, lo deja todo apagado.  Si Windows ya tiene abierta SDC2 (UEFI
 * con la microSD en el ACPI), se callan sus interrupciones durante la prueba y luego se le devuelven.
 * Primera prueba (22-dic, tablet con la ranura rota, sin tarjeta): L5/L7/L22 aceptados, controladora 10000072 lista,
 * CMD8 y CMD55 acaban por tiempo.  La UEFI ya deja encendidos los relojes de SDC2 (100 MHz). */
#define SDC2_BASE     0x04784000ull
#define TLMM_SOUTH    0x00900000ull
#define SDC2_PADS     0x73000
#define SDC2_APPS     0x1E004
#define SDC2_AHB      0x1E008
#define SDC2_RCGR     0x1E00C

typedef struct _SDC { PUCHAR Gcc, Tlmm, Cd, Hc; } SDC;

#define H32(o)     READ_REGISTER_ULONG((PULONG)(s->Hc + (o)))
#define HW32(o, v) WRITE_REGISTER_ULONG((PULONG)(s->Hc + (o)), (v))
#define H16(o)     READ_REGISTER_USHORT((PUSHORT)(s->Hc + (o)))
#define HW16(o, v) WRITE_REGISTER_USHORT((PUSHORT)(s->Hc + (o)), (USHORT)(v))
#define H8(o)      READ_REGISTER_UCHAR((PUCHAR)(s->Hc + (o)))
#define HW8(o, v)  WRITE_REGISTER_UCHAR((PUCHAR)(s->Hc + (o)), (UCHAR)(v))
#define G32(o)     READ_REGISTER_ULONG((PULONG)(s->Gcc + (o)))
#define GW32(o, v) WRITE_REGISTER_ULONG((PULONG)(s->Gcc + (o)), (v))

static PUCHAR SdMapa(ULONGLONG Dir, SIZE_T Tam)
{
    PHYSICAL_ADDRESS pa;
    pa.QuadPart = (LONGLONG)Dir;
    return (PUCHAR)MmMapIoSpaceEx(pa, Tam, PAGE_READWRITE | PAGE_NOCACHE);
}

static BOOLEAN SdRama(SDC *s, ULONG Cbcr, PCSTR Nom)
{
    GW32(Cbcr, G32(Cbcr) | 1);
    for (ULONG i = 0; i < 200; i++) {
        if (!(G32(Cbcr) & 0x80000000u)) return TRUE;
        KeStallExecutionProcessor(5);
    }
    Log("SD: el reloj %s no se enciende (CBCR %08X)", Nom, G32(Cbcr));
    return FALSE;
}

/* 400 kHz = 19,2 MHz / 12 * 1/4 (tabla de gcc-sm6115.c) */
static BOOLEAN SdReloj400k(SDC *s)
{
    GW32(SDC2_RCGR + 8, 1);
    GW32(SDC2_RCGR + 12, 0xFC);
    GW32(SDC2_RCGR + 16, 0xFB);
    GW32(SDC2_RCGR + 4, 23u | (2u << 12));
    GW32(SDC2_RCGR, G32(SDC2_RCGR) | 1);
    for (ULONG i = 0; i < 500 && (G32(SDC2_RCGR) & 1); i++) KeStallExecutionProcessor(1);
    if (G32(SDC2_RCGR) & 1) { Log("SD: el RCG no acepta 400 kHz (CMD %08X)", G32(SDC2_RCGR)); return FALSE; }
    return TRUE;
}

/* La controladora de Qualcomm avisa de cada cambio de alimentacion (bits 0-1 corriente fuera/dentro, 2-3 senales a
 * 1,8 V / 3 V) y espera el visto bueno, como sdhci_msm_handle_pwr_irq.  Sin el, un reset con la corriente dada no
 * termina nunca (22-dic).  Las senales a 1,8 V se rechazan: L5 sigue a 2,96 V. */
static ULONG SdAviso(PUCHAR Hc)
{
    ULONG st = READ_REGISTER_ULONG((PULONG)(Hc + 0x240)) & 0xF, ok = 0;
    if (!st) return 0;
    WRITE_REGISTER_ULONG((PULONG)(Hc + 0x248), st);
    for (ULONG i = 0; i < 10 && (READ_REGISTER_ULONG((PULONG)(Hc + 0x240)) & st); i++) {
        KeStallExecutionProcessor(10);
        WRITE_REGISTER_ULONG((PULONG)(Hc + 0x248), st);
    }
    if (st & 3) ok |= 1;
    if (st & 4) ok |= 8;
    if (st & 8) ok |= 4;
    KeMemoryBarrier();
    WRITE_REGISTER_ULONG((PULONG)(Hc + 0x24C), ok);
    return st;
}

static VOID SdVistoBueno(SDC *s)
{
    for (ULONG i = 0; i < 20; i++) {
        ULONG st = SdAviso(s->Hc);
        if (st) Log("SD: aviso de alimentacion %X atendido", st);
        Espera(1);
    }
}

static BOOLEAN SdReset(SDC *s, UCHAR Bits)
{
    HW8(0x2F, Bits);
    for (ULONG i = 0; i < 100; i++) {
        ULONG st = SdAviso(s->Hc);
        if (st) Log("SD: aviso %X durante el reset %02X, atendido", st, Bits);
        if (!(H8(0x2F) & Bits)) return TRUE;
        Espera(1);
    }
    Log("SD: el reset %02X no termina", Bits);
    return FALSE;
}

/* Mientras Windows usa la tarjeta, el hilo del Bluetooth atiende los avisos (en Android es la interrupcion pwr_irq). */
/* Pines sdc2 (DT de la tablet).  Activos: clk 16 mA sin pull, cmd 10 mA y datos 16 mA con pull-up.  En reposo: 2, 2 y
 * 4 mA.  El _STA de SDC2 en el ACPI (acpi/t500-microsd.asl) mira los 3 bits bajos: con 7 la ranura existe. */
static VOID SdPines(PUCHAR Reg, BOOLEAN On)
{
    ULONG v = (3u << 11) | (3u << 9) | (On ? ((7u << 6) | (4u << 3) | 7u) : 1u);
    WRITE_REGISTER_ULONG((PULONG)Reg, (READ_REGISTER_ULONG((PULONG)Reg) & ~0xFFFFu) | v);
}

static PUCHAR g_SdHc, g_SdCd, g_SdPads;
static BOOLEAN g_SdPuesta;                  /* bandeja dentro y con corriente */
/* Avisa a la tarea T500-microSD (windows/t500-sd.ps1): deja SdLista = 1 (hay bandeja con corriente) o 0 en una clave
 * volatil y, si Evento, apunta un suceso de "T500Bt" en el registro Sistema (100 = metida, 101 = sacada), que es lo que
 * lanza la tarea.  Asi no hace falta ningun programa residente. */
static VOID SdMarcar(ULONG Lista, BOOLEAN Evento)
{
    UNICODE_STRING us = RTL_CONSTANT_STRING(L"\\Registry\\Machine\\SYSTEM\\CurrentControlSet\\Services\\T500Bt\\Sesion");
    UNICODE_STRING n = RTL_CONSTANT_STRING(L"SdLista");
    OBJECT_ATTRIBUTES oa;
    HANDLE h;
    InitializeObjectAttributes(&oa, &us, OBJ_KERNEL_HANDLE | OBJ_CASE_INSENSITIVE, NULL, NULL);
    if (NT_SUCCESS(ZwOpenKey(&h, KEY_SET_VALUE, &oa))) {
        ZwSetValueKey(h, &n, 0, REG_DWORD, &Lista, sizeof(Lista));
        ZwClose(h);
    }
    if (Evento) {
        PIO_ERROR_LOG_PACKET e = (PIO_ERROR_LOG_PACKET)IoAllocateErrorLogEntry(WdfDriverWdmGetDriverObject(WdfGetDriver()), sizeof(IO_ERROR_LOG_PACKET));
        if (e) {
            RtlZeroMemory(e, sizeof(*e));
            e->ErrorCode = (NTSTATUS)(0x60050000u | (Lista ? 100 : 101));      /* informativo, de cliente */
            IoWriteErrorLogEntry(e);
        }
    }
}

static VOID SdResumen(VOID)
{
    if (!g_SdHc) return;
    Log("SD: estado: PRESENT %08X HOST/POWER %08X CLOCK %04X HOST2 %04X INT %08X SIGNAL %08X CAPS1 %08X CMD %04X",
        READ_REGISTER_ULONG((PULONG)(g_SdHc + 0x24)), READ_REGISTER_ULONG((PULONG)(g_SdHc + 0x28)),
        READ_REGISTER_USHORT((PUSHORT)(g_SdHc + 0x2C)), READ_REGISTER_USHORT((PUSHORT)(g_SdHc + 0x3E)),
        READ_REGISTER_ULONG((PULONG)(g_SdHc + 0x30)), READ_REGISTER_ULONG((PULONG)(g_SdHc + 0x38)),
        READ_REGISTER_ULONG((PULONG)(g_SdHc + 0x44)), READ_REGISTER_USHORT((PUSHORT)(g_SdHc + 0x0E)));
}

static VOID SdAtender(VOID)
{
    static ULONG n, veces, nivel = 2, iguales;
    static BOOLEAN encendida;
    static ULONGLONG ultCd;
    static ULONGLONG ultimo;
    ULONGLONG ahora = KeQueryInterruptTime() / 10000;
    ULONG st;
    if (!g_SdHc) return;
    if (veces < 40 && ahora - ultimo >= 15000) { ultimo = ahora; veces++; SdResumen(); }    /* los primeros 10 min */
    /* Bandeja (GPIO 88, activo alto con pull-up, como en Android): al sacarla se corta la corriente y al meterla se
     * vuelve a dar, para que la tarjeta nueva empiece de cero.  Detecta la bandeja, no la tarjeta. */
    if (g_SdCd && g_GlOk && ahora - ultCd >= 300) {
        ULONG v = READ_REGISTER_ULONG((PULONG)(g_SdCd + 4)) & 1;
        ultCd = ahora;
        if (v != nivel) { nivel = v; iguales = 0; } else if (iguales < 100) iguales++;
        if (!v && g_SdPuesta && iguales >= 1) {
            g_SdPuesta = FALSE;
            Log("SD: bandeja fuera");
            SdPines(g_SdPads, FALSE);
            PedirLdoMa(&g_Gl, 5, FALSE, 0, 0, 20);
            PedirLdoMa(&g_Gl, 22, FALSE, 0, 0, 21);
            SdMarcar(0, TRUE);
        } else if (v && !g_SdPuesta && iguales == 3) {
            Log("SD: bandeja dentro");
            if (PedirLdoMa(&g_Gl, 22, TRUE, 2960000, 800, 22) && PedirLdoMa(&g_Gl, 5, TRUE, 2960000, 22, 23)) encendida = TRUE;
        } else if (v && !g_SdPuesta && encendida && iguales == 5) {
            g_SdPuesta = TRUE;
            encendida = FALSE;
            SdPines(g_SdPads, TRUE);
            SdMarcar(1, TRUE);
        }
        if (!v) encendida = FALSE;
    }
    st = SdAviso(g_SdHc);
    if (st && n < 40) {
        n++;
        Log("SD: Windows: aviso %X atendido (CLOCK %04X HOST/POWER %08X HOST2 %04X)", st, READ_REGISTER_USHORT((PUSHORT)(g_SdHc + 0x2C)),
            READ_REGISTER_ULONG((PULONG)(g_SdHc + 0x28)), READ_REGISTER_USHORT((PUSHORT)(g_SdHc + 0x3E)));
    }
}

/* Flags: respuesta 1 = 136 bits, 2 = 48 bits; 8 = CRC; 0x10 = indice; 0x20 = con datos (lectura de 1 bloque). */
static BOOLEAN SdOrden(SDC *s, ULONG Idx, ULONG Arg, ULONG Flags, PULONG Resp)
{
    ULONG st = 0;
    for (ULONG i = 0; i < 100 && (H32(0x24) & ((Flags & 0x20) ? 3 : 1)); i++) Espera(1);
    HW32(0x30, 0xFFFFFFFF);
    HW32(0x08, Arg);
    KeMemoryBarrier();
    HW32(0x0C, (((Idx << 8) | Flags) << 16) | ((Flags & 0x20) ? 0x10 : 0));   /* modo + orden, en una escritura */
    for (ULONG i = 0; i < 200; i++) {
        st = H32(0x30);
        if (st & 0x8001) break;
        Espera(1);
    }
    if (!(st & 1) || (st & 0x8000)) {
        Log("SD: CMD%u sin respuesta valida (INT %08X, PRESENT %08X)", Idx, st, H32(0x24));
        SdReset(s, 2);
        HW32(0x30, 0xFFFFFFFF);
        return FALSE;
    }
    HW32(0x30, 1);
    if (Resp) for (ULONG k = 0; k < 4; k++) Resp[k] = H32(0x10 + 4 * k);
    return TRUE;
}

/* TRUE si contesta una tarjeta. */
static BOOLEAN SdTarjeta(SDC *s)
{
    ULONG r[4] = { 0 }, rca, ocr = 0;
    BOOLEAN v2, lista = FALSE;
    if (!SdReset(s, 1)) return FALSE;
    HW32(0x20C, 0xA9C);                         /* CORE_VENDOR_SPEC_POR_VAL */
    HW32(0x34, 0xFFFFFFFF);                     /* estados si, interrupciones no */
    HW32(0x38, 0);
    HW8(0x29, 0x0F);                            /* 3,3 V, encendido */
    SdVistoBueno(s);
    HW8(0x28, 0);                               /* 1 bit, velocidad normal */
    HW8(0x2E, 0x0E);
    HW16(0x2C, 1);
    for (ULONG i = 0; i < 100 && !(H16(0x2C) & 2); i++) Espera(1);
    HW16(0x2C, H16(0x2C) | 4);
    Espera(20);
    Log("SD: controladora lista: CLOCK %04X POWER %02X PRESENT %08X", H16(0x2C), H8(0x29), H32(0x24));

    SdOrden(s, 0, 0, 0, NULL);
    Espera(5);
    v2 = SdOrden(s, 8, 0x1AA, 2 | 8 | 0x10, r);
    if (v2) Log("SD: CMD8 -> %08X (%s)", r[0], (r[0] & 0xFFF) == 0x1AA ? "bien" : "raro");
    for (ULONG i = 0; i < 100; i++) {
        if (!SdOrden(s, 55, 0, 2 | 8 | 0x10, r)) break;
        if (!SdOrden(s, 41, 0x00FF8000 | (v2 ? 0x40000000 : 0), 2, r)) break;
        ocr = r[0];
        if (ocr & 0x80000000u) { lista = TRUE; break; }
        Espera(10);
    }
    if (!lista) { Log("SD: no contesta ninguna tarjeta (OCR %08X)", ocr); return v2; }
    Log("SD: TARJETA lista, OCR %08X (%s)", ocr, (ocr & 0x40000000) ? "SDHC/SDXC" : "SDSC");

    if (!SdOrden(s, 2, 0, 1 | 8, r)) return TRUE;
    Log("SD: modelo \"%c%c%c%c%c\"", (CHAR)(r[2] >> 24), (CHAR)(r[2] >> 16), (CHAR)(r[2] >> 8), (CHAR)r[2], (CHAR)(r[1] >> 24));
    if (!SdOrden(s, 3, 0, 2 | 8 | 0x10, r)) return TRUE;
    rca = r[0] & 0xFFFF0000;
    if (SdOrden(s, 9, rca, 1 | 8, r) && ((r[3] >> 22) & 3) == 1)
        Log("SD: capacidad %u MB", (((r[1] >> 8) & 0x3FFFFF) + 1) / 2);
    if (!SdOrden(s, 7, rca, 2 | 8 | 0x10, r)) return TRUE;
    SdOrden(s, 16, 512, 2 | 8 | 0x10, r);

    HW32(0x04, 512 | (1u << 16));               /* 1 bloque de 512 bytes */
    if (SdOrden(s, 17, 0, 2 | 8 | 0x10 | 0x20, r)) {
        ULONG st = 0, w = 0;
        for (ULONG i = 0; i < 500; i++) { st = H32(0x30); if (st & 0x8020) break; Espera(1); }
        if ((st & 0x20) && !(st & 0x8000)) {
            for (ULONG k = 0; k < 128; k++) w = H32(0x20);
            Log("SD: SECTOR 0 LEIDO, firma %02X%02X (%s)", (w >> 16) & 0xFF, w >> 24, (w >> 16) == 0xAA55 ? "bien" : "sin tabla de particiones");
        } else { Log("SD: el sector 0 no llega (INT %08X)", st); SdReset(s, 4); }
    }
    HW32(0x30, 0xFFFFFFFF);
    return TRUE;
}

/* Quita de las capacidades 1,8 V (CAPS bit 26) y SDR50/SDR104/DDR50 (CAPS1 bits 0-2), con los registros de
 * Qualcomm 0x21C/0x220, y pone el reloj de base real, 100 MHz (CAPS bits 8-15; decia 200 y Windows ponia la tarjeta
 * a 25 MHz en vez de 50: 11,3 MB/s medidos).  Comprueba que siguen quitados despues de un reset como el que hara Windows. */
static BOOLEAN SdSinUhs(SDC *s)
{
    ULONG c0 = H32(0x40), c1 = H32(0x44);
    HW32(0x21C, (c0 & ~((1u << 26) | 0xFF00u)) | (100u << 8));
    HW32(0x220, c1 & ~7u);
    KeMemoryBarrier();
    Log("SD: CAPS %08X/%08X -> %08X/%08X", c0, c1, H32(0x40), H32(0x44));
    if (!SdReset(s, 1)) return FALSE;
    Log("SD: CAPS despues de un reset %08X/%08X", H32(0x40), H32(0x44));
    return !(H32(0x44) & 7);
}

static VOID SdPrueba(GLINK *g)
{
    SDC sd = { 0 }, *s = &sd;
    ULONG rcg[4] = { 0 }, senal = 0, estado = 0;
    BOOLEAN hay = FALSE, segura = FALSE;
    Log("---- microSD: %s ----", g_MicroSd == 2 ? "encendido para Windows (MicroSd = 2)" : "prueba (MicroSd vuelve a 0)");
    s->Gcc = SdMapa(0x01400000ull, 0x001F0000);
    s->Tlmm = SdMapa(TLMM_SOUTH + SDC2_PADS, 0x1000);
    s->Cd = SdMapa(0x00D00000ull + 0x1000 * 88, 0x1000);
    s->Hc = SdMapa(SDC2_BASE, 0x1000);
    if (!s->Gcc || !s->Tlmm || !s->Cd || !s->Hc) { Log("SD: no se pudo mapear"); goto fin; }
    Log("SD: antes: APPS %08X AHB %08X RCG %08X/%08X pines %08X, deteccion (GPIO 88) CTL %08X nivel %u",
        G32(SDC2_APPS), G32(SDC2_AHB), G32(SDC2_RCGR), G32(SDC2_RCGR + 4), READ_REGISTER_ULONG((PULONG)s->Tlmm),
        READ_REGISTER_ULONG((PULONG)s->Cd), READ_REGISTER_ULONG((PULONG)(s->Cd + 4)) & 1);

    if (!PedirLdoMa(g, 7, TRUE, 1256000, 6, 10) || !PedirLdoMa(g, 22, TRUE, 2960000, 800, 11) ||
        !PedirLdoMa(g, 5, TRUE, 2960000, 22, 12)) goto apagar;
    Espera(20);
    SdPines(s->Tlmm, TRUE);
    /* Con el reloj apagado, tocar la controladora colgaria la tablet: primero los relojes */
    if (!SdRama(s, SDC2_AHB, "AHB") || !SdRama(s, SDC2_APPS, "APPS")) goto apagar;
    senal = H32(0x38); estado = H32(0x34);
    Log("SD: controladora: version %08X/%04X CAPS %08X PRESENT %08X SIGNAL %08X", H32(0x318), H16(0xFE), H32(0x40), H32(0x24), senal);
    if (senal) { Log("SD: Windows ya tiene abierta SDC2; se le quitan las interrupciones durante la prueba"); HW32(0x38, 0); }
    for (ULONG k = 0; k < 4; k++) rcg[k] = G32(SDC2_RCGR + 4 + 4 * k);
    if (SdReloj400k(s)) hay = SdTarjeta(s);
    if (hay || g_MicroSd == 2) {
        segura = SdSinUhs(s);
        if (!segura) { Log("SD: no se pueden quitar los modos de 1,8 V: por seguridad se apaga la tarjeta"); hay = FALSE; }
    }
    if (hay) Log("SD: hay tarjeta: se deja encendida");
    else { HW16(0x2C, 0); HW8(0x29, 0); SdVistoBueno(s); }
    /* el reloj, como estaba (la UEFI lo deja a 100 MHz) */
    HW16(0x2C, H16(0x2C) & ~4);
    for (ULONG k = 0; k < 4; k++) GW32(SDC2_RCGR + 4 + 4 * k, rcg[k]);
    GW32(SDC2_RCGR, G32(SDC2_RCGR) | 1);
    for (ULONG i = 0; i < 500 && (G32(SDC2_RCGR) & 1); i++) KeStallExecutionProcessor(1);
    HW32(0x30, 0xFFFFFFFF);
    HW32(0x34, estado);
    HW32(0x38, senal);
apagar:
    if (!hay) {
        if (!senal && g_MicroSd != 2) GW32(SDC2_APPS, G32(SDC2_APPS) & ~1u);
        PedirLdoMa(g, 5, FALSE, 0, 0, 13);
        PedirLdoMa(g, 22, FALSE, 0, 0, 14);
        PedirLdoMa(g, 7, FALSE, 0, 0, 15);
        Log("SD: sin tarjeta: alimentaciones apagadas");
    }
fin:
    Log("---- microSD: fin de la prueba ----");
    if (s->Gcc) MmUnmapIoSpace(s->Gcc, 0x001F0000);
    if (s->Tlmm) {
        if (!hay) SdPines(s->Tlmm, FALSE);
        if (s->Hc && segura && g_MicroSd == 2) g_SdPads = s->Tlmm; else MmUnmapIoSpace(s->Tlmm, 0x1000);
    }
    if (s->Hc && segura && g_MicroSd == 2) {                /* lo sigue usando SdAtender */
        g_SdHc = s->Hc;
        g_SdPuesta = hay;
        if (!hay) PedirLdoMa(g, 7, TRUE, 1256000, 6, 16);
    }
    if (s->Hc && !g_SdHc) MmUnmapIoSpace(s->Hc, 0x1000);
    if (g_SdHc) { WRITE_REGISTER_ULONG((PULONG)s->Cd, 3); g_SdCd = s->Cd; }     /* entrada, pull-up, 2 mA */
    else if (s->Cd) MmUnmapIoSpace(s->Cd, 0x1000);
}
