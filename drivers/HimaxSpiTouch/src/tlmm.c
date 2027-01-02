#include "tlmm.h"
#include "util.h"

/* El SM6115 tiene un único bloque TLMM en 0x00500000 para GPIO0..126. */
static PUCHAR TileFor(PDEVICE_CONTEXT Ctx, ULONG Gpio)
{
    return (Gpio <= 126) ? Ctx->Tlmm : NULL;
}

static ULONG TlmmRd(PDEVICE_CONTEXT Ctx, ULONG Gpio, ULONG Off)
{
    PUCHAR t = TileFor(Ctx, Gpio);
    return t ? READ_REGISTER_ULONG((volatile ULONG *)(t + Off)) : 0;
}

static VOID TlmmWr(PDEVICE_CONTEXT Ctx, ULONG Gpio, ULONG Off, ULONG Val)
{
    PUCHAR t = TileFor(Ctx, Gpio);
    if (t) WRITE_REGISTER_ULONG((volatile ULONG *)(t + Off), Val);
}

NTSTATUS TlmmConfigure(PDEVICE_CONTEXT Ctx)
{
    ULONG ctl;

    HxLog("ANTES: leer registros TLMM de GPIO80/31");
    HxLog("GPIO80 antes: CTL=%08X IO=%08X INTR_CFG=%08X",
          TlmmRd(Ctx, GPIO_TOUCH_IRQ, TLMM_CTL(GPIO_TOUCH_IRQ)),
          TlmmRd(Ctx, GPIO_TOUCH_IRQ, TLMM_IO(GPIO_TOUCH_IRQ)),
          TlmmRd(Ctx, GPIO_TOUCH_IRQ, TLMM_INTR_CFG(GPIO_TOUCH_IRQ)));
    if (GPIO_TOUCH_RST != 0)
        HxLog("GPIO%u (reset) antes: CTL=%08X IO=%08X", GPIO_TOUCH_RST,
              TlmmRd(Ctx, GPIO_TOUCH_RST, TLMM_CTL(GPIO_TOUCH_RST)),
              TlmmRd(Ctx, GPIO_TOUCH_RST, TLMM_IO(GPIO_TOUCH_RST)));

    /* QUP0 SE0: GPIO0..3, función qup0=1, drive 6 mA, sin pull (scuba.dts). */
    for (ULONG g = 0; g < 4; g++) {
        ctl = TlmmRd(Ctx, g, TLMM_CTL(g));
        ctl &= ~(TLMM_CTL_FUNC_MASK | TLMM_CTL_OE |
                 TLMM_CTL_PULL_MASK | TLMM_CTL_DRV_MASK);
        ctl |= (1u << TLMM_CTL_FUNC_SHIFT) | (2u << TLMM_CTL_DRV_SHIFT);
        TlmmWr(Ctx, g, TLMM_CTL(g), ctl);
    }

    /* GPIO80: IRQ táctil, GPIO input, pull-up y drive-strength 8 mA. */
    ctl = TlmmRd(Ctx, GPIO_TOUCH_IRQ, TLMM_CTL(GPIO_TOUCH_IRQ));
    ctl &= ~(TLMM_CTL_FUNC_MASK | TLMM_CTL_OE |
             TLMM_CTL_PULL_MASK | TLMM_CTL_DRV_MASK);
    ctl |= TLMM_CTL_PULL_UP | (3u << TLMM_CTL_DRV_SHIFT);
    TlmmWr(Ctx, GPIO_TOUCH_IRQ, TLMM_CTL(GPIO_TOUCH_IRQ), ctl);

    /* Detección de flanco de bajada con "raw status": el TLMM guarda el evento
     * en INTR_STATUS sin enviarlo al GIC (enable = 0), así el sondeo no pierde
     * pulsos cortos. Sin probar: si nunca se activa, el hilo de trabajo también
     * mira el nivel de la entrada. */
    ULONG icfg = TlmmRd(Ctx, GPIO_TOUCH_IRQ, TLMM_INTR_CFG(GPIO_TOUCH_IRQ));
    icfg &= ~(TLMM_INTR_ENABLE | TLMM_INTR_DET_MASK);
    icfg |= TLMM_INTR_DET_FALLING | TLMM_INTR_POL_HIGH | TLMM_INTR_RAW_STATUS;
    icfg &= ~TLMM_INTR_TARGET_MASK;
    icfg |= Ctx->Interrupt ? TLMM_INTR_TARGET_APSS : TLMM_INTR_TARGET_NONE;
    TlmmWr(Ctx, GPIO_TOUCH_IRQ, TLMM_INTR_CFG(GPIO_TOUCH_IRQ), icfg);
    TlmmWr(Ctx, GPIO_TOUCH_IRQ, TLMM_INTR_STATUS(GPIO_TOUCH_IRQ), 0);

    /* GPIO74: reset táctil según pmx_ts_reset_active del DTB de gta4lwifi.
     * Salida alta, pull-up y drive-strength de 8 mA. */
    if (GPIO_TOUCH_RST == 0) {
        HxLog("sin pin de reset: no se toca ningún GPIO de reset");
    } else if (((ctl = TlmmRd(Ctx, GPIO_TOUCH_RST, TLMM_CTL(GPIO_TOUCH_RST))) & TLMM_CTL_FUNC_MASK) == 0
               && (ctl & TLMM_CTL_OE)) {
        /* Ya es GPIO de salida (lo dejó el bootloader): no tocar CTL, solo asegurar nivel alto. */
        HxLog("GPIO%u ya es salida GPIO (CTL=%08X); se conserva", GPIO_TOUCH_RST, ctl);
        TlmmWr(Ctx, GPIO_TOUCH_RST, TLMM_IO(GPIO_TOUCH_RST), TLMM_IO_OUT);
    } else if ((ctl & TLMM_CTL_FUNC_MASK) != 0) {
        HxLog("GPIO%u está en función %u, no GPIO: no se toca (ResetGpio incorrecto)",
              GPIO_TOUCH_RST, (ctl & TLMM_CTL_FUNC_MASK) >> 2);
        return STATUS_DEVICE_CONFIGURATION_ERROR;
    } else {
        HxLog("GPIO%u: configurando como salida alta (CTL antes=%08X)", GPIO_TOUCH_RST, ctl);
        TlmmWr(Ctx, GPIO_TOUCH_RST, TLMM_IO(GPIO_TOUCH_RST), TLMM_IO_OUT);
        ctl &= ~(TLMM_CTL_FUNC_MASK | TLMM_CTL_PULL_MASK | TLMM_CTL_DRV_MASK);
        ctl |= TLMM_CTL_OE | TLMM_CTL_PULL_UP | (3u << TLMM_CTL_DRV_SHIFT);
        TlmmWr(Ctx, GPIO_TOUCH_RST, TLMM_CTL(GPIO_TOUCH_RST), ctl);
    }

    for (ULONG g = 0; g < 4; g++)
        HxLog("GPIO%u (QUP0 SPI) CTL=%08X", g, TlmmRd(Ctx, g, TLMM_CTL(g)));
    return STATUS_SUCCESS;
}

ULONG TlmmReadRaw(PDEVICE_CONTEXT Ctx, ULONG Gpio, ULONG Off)
{
    return TlmmRd(Ctx, Gpio, (Off == 0 ? TLMM_CTL(Gpio) : Off == 4 ? TLMM_IO(Gpio) :
                              Off == 8 ? TLMM_INTR_CFG(Gpio) : TLMM_INTR_STATUS(Gpio)));
}

ULONG TlmmReadInput(PDEVICE_CONTEXT Ctx, ULONG Gpio)
{
    return TlmmRd(Ctx, Gpio, TLMM_IO(Gpio)) & TLMM_IO_IN;
}

VOID TlmmWriteOutput(PDEVICE_CONTEXT Ctx, ULONG Gpio, ULONG Value)
{
    TlmmWr(Ctx, Gpio, TLMM_IO(Gpio), Value ? TLMM_IO_OUT : 0);
}

/* Con interrupción real: activa (o quita) el envío del flanco de GPIO80 al resumen del TLMM. */
VOID TlmmTouchIrqEnable(PDEVICE_CONTEXT Ctx, BOOLEAN On)
{
    ULONG icfg = TlmmRd(Ctx, GPIO_TOUCH_IRQ, TLMM_INTR_CFG(GPIO_TOUCH_IRQ));
    if (On) icfg |= TLMM_INTR_ENABLE; else icfg &= ~TLMM_INTR_ENABLE;
    TlmmWr(Ctx, GPIO_TOUCH_IRQ, TLMM_INTR_CFG(GPIO_TOUCH_IRQ), icfg);
}

/* Llamada desde la ISR (DIRQL): solo registros. */
BOOLEAN TlmmTouchIsrAck(PDEVICE_CONTEXT Ctx)
{
    if (TlmmRd(Ctx, GPIO_TOUCH_IRQ, TLMM_INTR_STATUS(GPIO_TOUCH_IRQ)) & 1) {
        TlmmWr(Ctx, GPIO_TOUCH_IRQ, TLMM_INTR_STATUS(GPIO_TOUCH_IRQ), 0);
        return TRUE;
    }
    return FALSE;
}

/* Tiles del TLMM del SM6115 (pinctrl-sm6115.c): pin -> 0 oeste (0x500000), 1 sur (0x900000), 2 este (0xD00000). */
static const UCHAR g_Tile[113] = {
    0, 0, 0, 0, 0, 0, 0, 0, 2, 2, 2, 2, 0, 0, 0, 0, 0, 0, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 2, 2, 0, 2, 2, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1
};

/* NO USAR: leer los registros de algunos GPIO (protegidos por TrustZone) reinicia la tablet al momento
 * (15-dic).  Se deja por si se averigua qué pines se pueden leer.
 * Idea original: que ningún otro GPIO mande interrupciones a la CPU, porque el resumen es por nivel. */
VOID TlmmQuitarIrqAjenas(VOID)
{
    static const ULONGLONG base[3] = { 0x00500000ULL, 0x00900000ULL, 0x00D00000ULL };
    PUCHAR m[3] = { 0 };
    for (int i = 0; i < 3; i++) {
        PHYSICAL_ADDRESS pa; pa.QuadPart = (LONGLONG)base[i];
        m[i] = (PUCHAR)MmMapIoSpaceEx(pa, 0x400000, PAGE_READWRITE | PAGE_NOCACHE);
    }
    ULONG quitadas = 0;
    for (ULONG g = 0; g < 113; g++) {
        PUCHAR t = m[g_Tile[g]];
        if (!t || g == GPIO_TOUCH_IRQ) continue;
        volatile ULONG *cfg = (volatile ULONG *)(t + TLMM_INTR_CFG(g));
        ULONG v = READ_REGISTER_ULONG(cfg);
        if ((v & TLMM_INTR_ENABLE) && (v & TLMM_INTR_TARGET_MASK) == TLMM_INTR_TARGET_APSS) {
            WRITE_REGISTER_ULONG(cfg, v & ~TLMM_INTR_ENABLE);
            WRITE_REGISTER_ULONG((volatile ULONG *)(t + TLMM_INTR_STATUS(g)), 0);
            HxLog("IRQ: GPIO%u tenía la interrupción hacia la CPU (INTR_CFG=%08X); desactivada", g, v);
            quitadas++;
        }
    }
    for (int i = 0; i < 3; i++) if (m[i]) MmUnmapIoSpace(m[i], 0x400000);
    HxLog("IRQ: revisados los GPIO del TLMM, %u interrupciones ajenas desactivadas", quitadas);
}

BOOLEAN TlmmTouchEdgePending(PDEVICE_CONTEXT Ctx)
{
    if (TlmmRd(Ctx, GPIO_TOUCH_IRQ, TLMM_INTR_STATUS(GPIO_TOUCH_IRQ)) & 1) {
        TlmmWr(Ctx, GPIO_TOUCH_IRQ, TLMM_INTR_STATUS(GPIO_TOUCH_IRQ), 0);
        return TRUE;
    }
    return FALSE;
}
