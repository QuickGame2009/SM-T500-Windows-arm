/*
 * amp.h - T500Dsp: los cuatro amplificadores FS1801 (0x34 a 0x37), en los pines 4 (datos) y 5 (reloj).  Lo incluye dsp.c.
 * DE MOMENTO SOLO SE LEEN: no hay ninguna funcion que escriba en sus registros.  I2C por software, como en T500Pmic (i2cbb.c).
 */
#pragma once
static PUCHAR g_Tlmm; static ULONG g_Ctl[2], g_CtlAntes[2];
static VOID Pin(ULONG I, BOOLEAN Alto) { W32(g_Tlmm, 0x1000 * I, g_Ctl[I] | (Alto ? 0 : 1u << 9)); KeStallExecutionProcessor(5); }
static ULONG Sda(VOID) { return R32(g_Tlmm, 4) & 1; }
static BOOLEAN Scl1(VOID) { Pin(1, TRUE); for (ULONG t = 0; t < 1000; t++) { if (R32(g_Tlmm, 0x1004) & 1) return TRUE; KeStallExecutionProcessor(1); } return FALSE; }

static BOOLEAN AmpAbrir(VOID)
{
    BOOLEAN ok;
    g_Tlmm = Mapa(0x00504000ull, 0x2000, PAGE_NOCACHE);
    if (!g_Tlmm) return FALSE;
    for (ULONG i = 0; i < 2; i++) {
        g_CtlAntes[i] = R32(g_Tlmm, 0x1000 * i);
        if (!(g_CtlAntes[i] & (15u << 2)) && (g_CtlAntes[i] & (1u << 9))) { Log("AMP: el pin %u es una salida (%08X): no se toca", 4 + i, g_CtlAntes[i]); MmUnmapIoSpace(g_Tlmm, 0x2000); g_Tlmm = NULL; return FALSE; }
    }
    for (ULONG i = 0; i < 2; i++) { g_Ctl[i] = g_CtlAntes[i] & ~0x3FFu; W32(g_Tlmm, 0x1000 * i + 4, 0); W32(g_Tlmm, 0x1000 * i, g_Ctl[i]); }
    KeStallExecutionProcessor(20);
    ok = Sda() && (R32(g_Tlmm, 0x1004) & 1);
    Log("AMP: pines %08X %08X, %s", g_CtlAntes[0], g_CtlAntes[1], ok ? "libres" : "ocupados");
    return ok;
}
static VOID AmpCerrar(VOID) { if (g_Tlmm) { for (ULONG i = 0; i < 2; i++) W32(g_Tlmm, 0x1000 * i, g_CtlAntes[i]); MmUnmapIoSpace(g_Tlmm, 0x2000); g_Tlmm = NULL; } }

static BOOLEAN I2cByte(UCHAR V)
{
    BOOLEAN si;
    for (int i = 7; i >= 0; i--) { Pin(0, (BOOLEAN)((V >> i) & 1)); if (!Scl1()) return FALSE; Pin(1, FALSE); }
    Pin(0, TRUE); if (!Scl1()) return FALSE;
    si = !Sda(); Pin(1, FALSE);
    return si;
}
static UCHAR I2cLee(BOOLEAN Mas)
{
    UCHAR v = 0;
    Pin(0, TRUE);
    for (int i = 0; i < 8; i++) { Scl1(); v = (UCHAR)((v << 1) | Sda()); Pin(1, FALSE); }
    Pin(0, (BOOLEAN)!Mas); Scl1(); Pin(1, FALSE); Pin(0, TRUE);
    return v;
}
static VOID I2cIni(VOID) { Pin(0, TRUE); Scl1(); Pin(0, FALSE); Pin(1, FALSE); }
static VOID I2cFin(VOID) { Pin(0, FALSE); Scl1(); Pin(0, TRUE); }

static BOOLEAN AmpLee(UCHAR Dir, UCHAR Reg, USHORT *V)
{
    BOOLEAN ok;
    for (ULONG v = 0; v < 3; v++) {
        I2cIni();
        ok = I2cByte((UCHAR)(Dir << 1)) && I2cByte(Reg);
        if (ok) { I2cIni(); ok = I2cByte((UCHAR)(Dir << 1 | 1)); }
        if (ok) { *V = (USHORT)(I2cLee(TRUE) << 8); *V |= I2cLee(FALSE); }
        I2cFin();
        if (ok) return TRUE;
    }
    return FALSE;
}
static VOID AmpMirar(PCSTR Cuando)
{
    static const UCHAR reg[] = { 0x03, 0x00, 0x01, 0x02, 0x04, 0x05, 0x06, 0x09, 0x90, 0xC0, 0xC4 };
    for (UCHAR d = 0x34; d <= 0x37; d++) {
        USHORT v[ARRAYSIZE(reg)] = { 0 }; BOOLEAN ok = TRUE;
        for (ULONG i = 0; i < ARRAYSIZE(reg) && ok; i++) ok = AmpLee(d, reg[i], &v[i]);
        if (!ok) { Log("AMP %02X: no contesta", d); continue; }
        Log("AMP %02X (%s): id %04X, estado %04X, bateria %04X, temp %04X, i2s %04X, analog %04X, volumen %04X, encendido %04X, listo %04X, C0 %04X, pll %04X", d, Cuando,
            v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7], v[8], v[9], v[10]);
    }
}
