/*
 * amp.h - T500Dsp: los cuatro amplificadores FS1801 (0x34 a 0x37), en los pines 4 (datos) y 5 (reloj).  Lo incluye dsp.c.
 * I2C por software, como en T500Pmic (i2cbb.c).  Los ajustes (ecualizador y protecciones de cada altavoz) salen de fs1801.fsm, de la propia tablet, y la
 * resistencia medida en fabrica, de la memoria del amplificador (OTP), que NUNCA se escribe.
 * Mismo orden que en Linux, probado en esta tablet: github.com/jessijs/android_kernel_samsung_gta4lwifi_6.12 (patches/0007) y el driver de Samsung (fsm v3.0.2).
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
static VOID AmpMirar1(UCHAR D, PCSTR Cuando)
{
    static const UCHAR reg[] = { 0x03, 0x00, 0x01, 0x02, 0x04, 0x05, 0x06, 0x09, 0x90, 0xC0, 0xC4, 0xBD };
    USHORT v[ARRAYSIZE(reg)] = { 0 }; BOOLEAN ok = TRUE;
    for (ULONG i = 0; i < ARRAYSIZE(reg) && ok; i++) ok = AmpLee(D, reg[i], &v[i]);
    if (!ok) { Log("AMP %02X: no contesta", D); return; }
    Log("AMP %02X (%s): id %04X, estado %04X, bateria %04X, temp %04X, i2s %04X, analog %04X, volumen %04X, encendido %04X, listo %04X, C0 %04X, pll %04X, digital %04X", D, Cuando,
        v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7], v[8], v[9], v[10], v[11]);
}

static BOOLEAN AmpPon(UCHAR Dir, UCHAR Reg, USHORT V)
{
    if (Dir < 0x34 || Dir > 0x37 || (Reg >= 0xDC && Reg != 0xE3)) return FALSE;      /* DC-DE: ordenes de grabar la calibracion de fabrica; E3 lo cambia el fichero de ajustes de Samsung y no se graba */
    for (ULONG v = 0; v < 3; v++) {
        BOOLEAN ok;
        I2cIni();
        ok = I2cByte((UCHAR)(Dir << 1)) && I2cByte(Reg) && I2cByte((UCHAR)(V >> 8)) && I2cByte((UCHAR)V);
        I2cFin();
        if (ok) return TRUE;
    }
    return FALSE;
}
static BOOLEAN AmpPon32(UCHAR Dir, UCHAR Reg, ULONG V)
{
    BOOLEAN ok;
    I2cIni();
    ok = I2cByte((UCHAR)(Dir << 1)) && I2cByte(Reg) && I2cByte((UCHAR)(V >> 8)) && I2cByte((UCHAR)V) && I2cByte((UCHAR)(V >> 24)) && I2cByte((UCHAR)(V >> 16));
    I2cFin();
    return ok;
}
static BOOLEAN AmpCambia(UCHAR Dir, UCHAR Reg, USHORT Masc, USHORT V)
{
    USHORT a = 0;
    return AmpLee(Dir, Reg, &a) && AmpPon(Dir, Reg, (USHORT)((a & ~Masc) | (V & Masc)));
}

typedef struct { UCHAR Dir; const UCHAR *F; ULONG Ini, Fin; USHORT Ver, Id, Info[17]; BOOLEAN Listo, On, Calib, Mal; UCHAR Fallos; } AMP;
static AMP g_Amp[4]; static PUCHAR g_Fsm; static ULONG g_FsmTam;
static USHORT U16(const UCHAR *P) { return (USHORT)(P[0] | (P[1] << 8)); }
static ULONG U32(const UCHAR *P) { return U16(P) | ((ULONG)U16(P + 2) << 16); }

/* la lista N del tipo Tipo: 1 altavoz, 2 comunes, 3 por uso, 4 ecualizador, 5 estereo, 6 recorrido */
static const UCHAR *FsmLista(const AMP *A, ULONG Tipo, ULONG N, ULONG *Cuantos)
{
    static const UCHAR cab[7] = { 2, 2, 2, 2, 4, 2, 2 }, cada[7] = { 0, 2, 4, 6, 4, 2, 4 };
    ULONG b = A->Ini + 40, n = U16(A->F + A->Ini + 26);
    for (ULONG i = 0; i < n; i++) {
        ULONG o = U16(A->F + b + 4 * i), t = U16(A->F + b + 4 * i + 2);
        if (t != Tipo || t > 6 || N--) continue;
        if (b + o + 4 > A->Fin) return NULL;
        *Cuantos = U16(A->F + b + o);
        return b + o + cab[t] + cada[t] * *Cuantos <= A->Fin ? A->F + b + o : NULL;
    }
    return NULL;
}

static BOOLEAN FsmAbrir(VOID)
{
    USHORT c = 0; ULONG n, hay = 0;
    g_Fsm = Leer(L"fs1801.fsm", &g_FsmTam);
    if (!g_Fsm) return FALSE;
    if (g_FsmTam < 28 || g_FsmTam > 0xFFFF || U16(g_Fsm + 22) != g_FsmTam || 28 + 4u * U16(g_Fsm + 26) > g_FsmTam) { Log("AMP: fs1801.fsm no vale"); return FALSE; }
    for (ULONG i = 26; i < g_FsmTam; i++) { c ^= g_Fsm[i]; for (ULONG k = 0; k < 8; k++) c = (USHORT)(c & 1 ? (c >> 1) ^ 0xA001 : c >> 1); }
    if (c != U16(g_Fsm + 24)) { Log("AMP: fs1801.fsm danado (%04X, %04X)", c, U16(g_Fsm + 24)); return FALSE; }
    n = U16(g_Fsm + 26);
    for (ULONG i = 0; i < n; i++) {
        ULONG o = U16(g_Fsm + 28 + 4 * i), k; AMP *a; const UCHAR *p;
        if (U16(g_Fsm + 30 + 4 * i) || o + 40 > g_FsmTam || o + 40 + 4u * U16(g_Fsm + o + 26) > g_FsmTam) continue;
        k = U16(g_Fsm + o + 30);
        if (k < 0x34 || k > 0x37 || g_Fsm[o + 33] != 0x0A || !(g_Fsm[o + 1] & 0x80)) continue;
        a = &g_Amp[k - 0x34];
        RtlZeroMemory(a, sizeof(*a));
        a->Dir = (UCHAR)k; a->F = g_Fsm; a->Ini = o; a->Fin = g_FsmTam; a->Ver = U16(g_Fsm + o);
        p = FsmLista(a, 1, 0, &k);
        if (!p || k <= 4) continue;
        for (ULONG q = 0; q < min(k, 17); q++) a->Info[q] = U16(p + 2 + 2 * q);
        if ((a->Ver >> 8) != 0x93 || !a->Info[15]) a->Info[15] = 2300;
        hay++;
    }
    Log("AMP: ajustes para %u altavoces", hay);
    return hay == 4;
}

/* Que: 0 amplificador en marcha, 1 ademas midiendo, 2 parado, 3 parado y sin medir, 4 sin senal de control */
static BOOLEAN AmpEspera(AMP *A, ULONG Que)
{
    USHORT s = 0, b = 0, d = 0;
    for (ULONG i = 0; i < 70; i++) {
        BOOLEAN ok;
        if (!FlujoEspera(5)) return FALSE;
        if (Que < 2) {
            ok = AmpLee(A->Dir, 0x00, &s) && AmpLee(A->Dir, 0xC0, &b) && (s & 0x42) == 0x42 && (b & 0x8000);
            if (ok && Que == 1) ok = AmpLee(A->Dir, 0xBD, &d) && (d & 3) == 3;
        } else if (Que == 4) ok = AmpLee(A->Dir, 0xAF, &d) && (d & 0x4000);
        else ok = AmpLee(A->Dir, 0xBD, &d) && !(d & (Que == 2 ? 2 : 3));
        if (ok) return TRUE;
    }
    Log("AMP %02X: no llega al estado %u (estado %04X, elevador %04X, digital %04X)", A->Dir, Que, s, b, d);
    return FALSE;
}

static BOOLEAN AmpUnidad(AMP *A, USHORT Bf, USHORT V)
{
    ULONG pos = (Bf >> 8) & 15, len = (Bf >> 12) & 15;
    if (!pos && len == 15) return AmpPon(A->Dir, (UCHAR)Bf, V);
    { USHORT m = (USHORT)((((1u << (len + 1)) - 1) << pos) & 0xFFFF); return AmpCambia(A->Dir, (UCHAR)Bf, m, (USHORT)(V << pos)); }
}
static BOOLEAN AmpLlave(AMP *A, BOOLEAN On) { return AmpPon(A->Dir, 0x0B, On ? 0xCA91 : 0); }

static BOOLEAN AmpEq(AMP *A, ULONG Ram, USHORT Uso)
{
    ULONG n; const UCHAR *p; BOOLEAN ok;
    for (ULONG k = 0; (p = FsmLista(A, 4, k, &n)) != NULL; k++) if (U16(p + 2) & Uso) break;
    if (!p) return TRUE;
    if (n != 0x69) return FALSE;
    ok = AmpPon(A->Dir, 0xA6, (USHORT)(Ram ? n : 0));
    for (ULONG i = 0; i < n && ok; i++) { ok = AmpPon32(A->Dir, 0xA2, U32(p + 4 + 4 * i)); if (!(i & 15)) ok = ok && FlujoAtender(); }
    return ok;
}

/* ---- protecciones: umbrales a partir de la resistencia de fabrica ---- */
static ULONG AmpZm(const AMP *A, ULONG Rs, ULONG D) { return D ? (((ULONG)A->Info[15] * (Rs & 0xFF)) << 10) / D : 0xFFFF; }
static USHORT AmpUmbral(const AMP *A, ULONG Rs, ULONG Cual, ULONG Zm)
{
    ULONG64 r; LONG t;
    if (!A->Info[Cual]) return 0;
    t = (LONG)((ULONG)A->Info[Cual] * A->Info[0] / 100) - (A->Info[2] >> 1);
    r = (ULONG64)Zm * 0xFFFF / (ULONG)(0xFFFF + (LONG)A->Info[1] * t);
    if (A->Info[4]) r = AmpZm(A, Rs, AmpZm(A, Rs, (ULONG)r) + A->Info[4]);
    return (USHORT)r;
}
static BOOLEAN AmpProteger(AMP *A)
{
    static const UCHAR reg[4] = { 0xCC, 0xCB, 0xCA, 0xC9 }, cual[4] = { 5, 6, 7, 8 };
    USHORT pll = 0, otp = 0, rs = 0; ULONG mag = (ULONG)A->Info[3] << 10, tol = A->Info[3] <= 10 ? 30 : 20, b, des, re, zm, n; BOOLEAN ok;
    if (!AmpLee(A->Dir, 0xC4, &pll)) return FALSE;
    ok = AmpPon(A->Dir, 0xC4, 0x000F) && AmpLlave(A, TRUE) && AmpLee(A->Dir, 0xE8, &otp);
    if (ok) {
        b = otp >> 8; if (b == 0x7F) b = 0;
        des = (b & 0x7F) * (mag * tol / 12700 + 1);
        re = (b & 0x80) ? mag - des : mag + des;
        n = otp == 0xFF10 ? 0 : (ULONG)(otp & 0xFF) - 0x10 + 1;
        if (!AmpLee(A->Dir, 0xE6, &rs) || !rs) rs = 0x8F;
        Log("AMP %02X: resistencia de fabrica %u.%02u ohmios (%04X, ajuste %04X)", A->Dir, re >> 10, ((re & 1023) * 100) >> 10, otp, rs);
        A->Calib = n > 0 && n < 15 && re >= mag * (100 - tol) / 100 && re <= mag * (100 + tol) / 100;
        if (A->Calib) {
            zm = AmpZm(A, rs, re);
            if ((A->Ver >> 8) == 0x93 && A->Id == 0x05B1) {
                ok = AmpPon(A->Dir, 0xCC, AmpUmbral(A, rs, 5, zm)) && AmpPon(A->Dir, 0xC9, AmpUmbral(A, rs, 8, zm));
                for (ULONG i = 0; i < 6 && ok; i++) ok = AmpPon(A->Dir, (UCHAR)(0x64 + i), AmpUmbral(A, rs, 9 + i, zm));
            } else for (ULONG i = 0; i < 4 && ok; i++) ok = AmpPon(A->Dir, reg[i], AmpUmbral(A, rs, cual[i], zm));
            ok = ok && AmpPon(A->Dir, 0xBA, 0x0031);
        }
    }
    return AmpLlave(A, FALSE) && AmpPon(A->Dir, 0xC4, pll) && ok;
}

static BOOLEAN AmpPreparar(AMP *A)      /* cargar los ajustes; acaba apagado */
{
    USHORT v = 0, w = 0, sys = 0, pll = 0; ULONG i, n = 0; const UCHAR *p; BOOLEAN ok; UCHAR d = A->Dir;
    if (!AmpLee(d, 0x03, &A->Id)) { Log("AMP %02X: no contesta", d); return FALSE; }
    for (i = 0; i < 10; i++) {          /* reinicio */
        AmpPon(d, 0x09, 0x0002); AmpLee(d, 0x09, &v);
        if (!FlujoEspera(20)) return FALSE;
        if (AmpPon(d, 0x09, 0x0001) && AmpLee(d, 0x90, &v) && AmpLee(d, 0x90, &w) && v == w && (v == 0x0003 || v == 0x0300)) break;
    }
    if (i == 10) { Log("AMP %02X: no se reinicia (%04X)", d, v); return FALSE; }
    ok = AmpPon(d, 0xC4, 0x000A) && FlujoEspera(6) && AmpPon(d, 0x06, 0) && AmpLlave(A, TRUE) && AmpPon(d, 0xD3, 0x0100) && AmpPon(d, 0xC0, 0x15C0) && AmpPon(d, 0xC4, 0x000F) &&
         AmpPon(d, 0xAE, 0x0210) && AmpPon(d, 0xB9, 0xFFFF) && AmpPon(d, 0x09, 0) && AmpPon(d, 0xCD, 0x2004) && AmpPon(d, 0xA1, 0x1C92);
    if (ok && AmpLee(d, 0xE4, &v) && AmpLee(d, 0xC6, &w)) {             /* limite de temperatura, corregido con el de fabrica */
        LONG o = (v & 0x80) ? -(LONG)(v & 0x7F) : (v & 0x7F), lo = (w & 0xFF) + o, hi = (w >> 8) + o;
        if (lo >= 0 && lo <= 255 && hi >= 0 && hi <= 255) ok = AmpPon(d, 0xC6, (USHORT)((hi << 8) | lo));
    }
    ok = AmpLlave(A, FALSE) && ok;
    if (!ok) { Log("AMP %02X: falla al empezar", d); return FALSE; }
    /* ajustes */
    v = A->Info[3] == 4 ? 0 : A->Info[3] == 6 ? 1 : A->Info[3] == 7 ? 2 : 3;
    ok = AmpCambia(d, 0x09, 8, 0) && AmpCambia(d, 0x0A, 0x0600, (USHORT)(v << 9)) && AmpPon(d, 0x08, (USHORT)(A->Info[1] << 1)) && AmpEspera(A, 2) && AmpLlave(A, TRUE);
    if (ok && (p = FsmLista(A, 5, 0, &n)) != NULL && n >= 2) {
        for (i = 0; i < n - 2 && i < 14 && ok; i++) ok = AmpPon(d, (UCHAR)(0x70 + i), U16(p + 2 + 2 * i));
        ok = ok && AmpPon(d, 0x7E, U16(p + 2 + 2 * (n - 2))) && AmpPon(d, 0x7F, U16(p + 2 + 2 * (n - 1)));
    }
    if (ok && (p = FsmLista(A, 6, 0, &n)) != NULL) {
        ok = AmpPon(d, 0xA6, 0xD2);
        for (i = 0; i < n && ok; i++) { ok = AmpPon32(d, 0xA2, U32(p + 2 + 4 * i)); if (!(i & 15)) ok = ok && FlujoAtender(); }
    }
    ok = ok && AmpEq(A, 0, 1) && AmpEq(A, 1, 2);
    if (ok && (p = FsmLista(A, 2, 0, &n)) != NULL) for (i = 0; i < n && ok; i++) ok = AmpUnidad(A, U16(p + 2 + 4 * i), U16(p + 4 + 4 * i));
    ok = AmpLlave(A, FALSE) && ok;
    /* uso: musica */
    ok = ok && AmpLee(d, 0x09, &sys) && AmpLee(d, 0xC4, &pll) && AmpPon(d, 0xC4, (USHORT)(pll | 2)) && FlujoEspera(6);
    if (ok && (p = FsmLista(A, 3, 0, &n)) != NULL) for (i = 0; i < n && ok; i++) if (U16(p + 2 + 6 * i) & 1) ok = AmpUnidad(A, U16(p + 4 + 6 * i), U16(p + 6 + 6 * i));
    if (ok && AmpLee(d, 0xA1, &v) && (v & 0x1000)) ok = AmpLlave(A, TRUE) && AmpPon(d, 0x89, 0x9880) && AmpLlave(A, FALSE);
    ok = ok && AmpPon(d, 0xC4, pll) && AmpProteger(A);
    ok = AmpPon(d, 0x09, 0x0001) && ok;
    AmpEspera(A, 3);
    A->Listo = ok && A->Calib;          /* sin la calibracion de fabrica no hay protecciones: ese altavoz no se enciende */
    Log("AMP %02X: id %04X, ajustes %s", d, A->Id, A->Listo ? "puestos" : ok ? "puestos, pero sin calibracion: no se usa" : "MAL");
    return A->Listo;
}

static BOOLEAN AmpParar(AMP *A)
{
    BOOLEAN ok;
    A->On = FALSE;
    ok = AmpCambia(A->Dir, 0xAF, 0x2008, 0x2000);
    AmpEspera(A, 4);
    ok = AmpPon(A->Dir, 0x06, 0) && ok;
    ok = AmpCambia(A->Dir, 0x09, 8, 0) && ok;
    ok = AmpCambia(A->Dir, 0x09, 1, 1) && ok;
    AmpEspera(A, 3);
    ok = AmpPon(A->Dir, 0xC4, 0) && ok;
    if (!ok) Log("AMP %02X: no se para bien", A->Dir);
    return ok;
}

/* Donde esta cada uno, con la tablet apaisada (DT de Samsung): 34 arriba derecha, 35 arriba izquierda, 36 abajo izquierda, 37 abajo derecha.
 * Los que hacen de izquierda segun como este girada la pantalla: 0, 90, 180 y 270 grados (fsm_swap_channel). */
static ULONG g_Giro;
static USHORT AmpCanal(UCHAR D)
{
    static const UCHAR izq[4] = { 0x06, 0x03, 0x09, 0x0C };             /* un bit por altavoz: 1 = 34, 2 = 35, 4 = 36, 8 = 37 */
    return (izq[g_Giro & 3] >> (D - 0x34)) & 1 ? 1 : 2;
}
static BOOLEAN AmpSonar(AMP *A, UCHAR Vol)      /* necesita el reloj del sonido en marcha.  Vol: 255 = 0 dB, 0,375 dB por paso */
{
    UCHAR d = A->Dir; USHORT v; const USHORT canal = AmpCanal(d); BOOLEAN ok;
    if (!A->Listo || !AmpLee(d, 0x04, &v)) return FALSE;
    A->On = TRUE;
    ok = AmpCambia(d, 0xAE, 0x0100, 0x0100) && AmpPon(d, 0x04, (USHORT)((v & ~0xF01F) | (8 << 12) | (canal << 3) | 3)) && FlujoEspera(10) && AmpCambia(d, 0xAE, 0x0100, 0) &&
         AmpPon(d, 0xC4, 0) && FlujoEspera(2) && AmpLlave(A, TRUE) && AmpPon(d, 0xD0, 0x0100) && AmpPon(d, 0xC1, 0x0260) && AmpPon(d, 0xC2, 0x0100) && AmpPon(d, 0xC3, 0x0004) &&      /* 1,536 MHz */
         AmpPon(d, 0xC4, 0x000F) && AmpLlave(A, FALSE) && AmpCambia(d, 0x09, 1, 0);
    if (!ok || !AmpEspera(A, 0)) { AmpParar(A); return FALSE; }
    ok = AmpPon(d, 0x06, (USHORT)(Vol << 8)) && AmpCambia(d, 0x09, 8, 8);
    if (!ok || !AmpEspera(A, 1) || !FlujoEspera(11) || !AmpCambia(d, 0xAF, 0x2008, 0x2008)) { AmpParar(A); return FALSE; }
    return TRUE;
}
static BOOLEAN AmpGira(VOID)            /* cambiar de lado sonando: callados 10 ms, como fsm_swap_channel */
{
    BOOLEAN ok = TRUE; UCHAR toca[4] = { 0 };
    for (ULONG i = 0; i < 4; i++) {
        USHORT v; AMP *a = &g_Amp[i];
        if (!a->On || !AmpLee(a->Dir, 0x04, &v) || ((v >> 3) & 3) == AmpCanal(a->Dir)) continue;
        toca[i] = 1;
        ok = AmpCambia(a->Dir, 0xAE, 0x0100, 0x0100) && AmpPon(a->Dir, 0x04, (USHORT)((v & ~0x18) | (AmpCanal(a->Dir) << 3))) && ok;
    }
    ok = FlujoEspera(10) && ok;
    for (ULONG i = 0; i < 4; i++) if (toca[i]) ok = AmpCambia(g_Amp[i].Dir, 0xAE, 0x0100, 0) && ok;
    return ok;
}
static VOID AmpPararTodos(VOID) { for (ULONG i = 0; i < 4; i++) if (g_Amp[i].On) AmpParar(&g_Amp[i]); }
