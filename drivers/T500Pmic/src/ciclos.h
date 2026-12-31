/* ciclos.h - tope de tensión según los ciclos de la batería, y final de la carga, como Android (nodo qcom,qpnp-smb5 del dtbo).  Lo incluye pmic.c.
 *   Ciclos, por 100 (como los apunta Samsung): CiclosAndroid, lo que llevaba con Android, que ciclos.ps1 lee de la tablet al instalar;
 *   CiclosWindows, lo gastado desde entonces: suma lo que baja el %, también lo que baja apagada.  Sin CiclosAndroid se cuenta desde 400.
 *   El total se deja en \T500-ciclos.txt de la partición de arranque, para que la UEFI use el mismo tope al cargar apagada. */
#define CIC_SIN_DATO 0xFFFFFFFFu
#define CIC_DE_FABRICA 40000u
static const struct { ULONG Desde; USHORT FvMv; } g_TablaCiclos[] = { { 0, 4400 }, { 300, 4380 }, { 400, 4360 }, { 700, 4340 }, { 1000, 4290 } };
static ULONG g_CicAndroid = CIC_SIN_DATO, g_CicWin, g_FvTope = 4400, g_CicEsp = CIC_SIN_DATO, g_CicFallos;
static LONG  g_CicRef = -1, g_Lleno = 98, g_LlenoEsp = -1;      /* g_Lleno: % del medidor cuando ya no se carga mas; es lo que se ensena como 100 % */

static ULONG CiclosTotal(VOID) { return (g_CicAndroid == CIC_SIN_DATO ? CIC_DE_FABRICA : g_CicAndroid) + g_CicWin; }

static ULONG CiclosFv(ULONG Total)
{
    ULONG fv = 4400;
    for (ULONG i = 0; i < sizeof(g_TablaCiclos) / sizeof(g_TablaCiclos[0]); i++) if (Total / 100 >= g_TablaCiclos[i].Desde) fv = g_TablaCiclos[i].FvMv;
    return fv;
}

/* Con cada tope, hasta donde llega el medidor cortando a 300 mA (medido el 31-dic: 91,6 % con 4,36 V); las cargas completas lo afinan */
static LONG LlenoDe(ULONG Fv) { return Fv >= 4400 ? 98 : Fv >= 4380 ? 95 : Fv >= 4360 ? 92 : Fv >= 4340 ? 90 : 85; }
#define LLENO_MARGEN 6
static VOID LlenoLeer(VOID)
{
    LONG b = LlenoDe(g_FvMax), v = (LONG)ParamGet(L"PctLleno", 0);
    g_Lleno = ParamGet(L"PctLlenoFv", 0) == g_FvMax && v >= b - LLENO_MARGEN && v <= b + LLENO_MARGEN && v <= 100 ? v : b;
}

static VOID CiclosTope(VOID)
{
    ULONG fv = CiclosFv(CiclosTotal());
    if (fv > g_FvTope) fv = g_FvTope;
    if (fv == g_FvMax) return;
    HxLog("CARGA: %u ciclos (%s): tope %u mV", CiclosTotal() / 100, g_CicAndroid == CIC_SIN_DATO ? "sin el dato de Android" : "con los de Android", fv);
    g_FvMax = fv;
    LlenoLeer();
}

static VOID CiclosLeer(VOID)
{
    g_CicAndroid = ParamGet(L"CiclosAndroid", CIC_SIN_DATO);
    if (g_CicAndroid != CIC_SIN_DATO && g_CicAndroid > 500000) g_CicAndroid = CIC_SIN_DATO;
}

static VOID CiclosInit(VOID)
{
    CiclosLeer();
    g_CicWin = ParamGet(L"CiclosWindows", 0); if (g_CicWin > 500000) g_CicWin = 0;
    g_CicRef = (LONG)ParamGet(L"CiclosPct", (ULONG)-1); if (g_CicRef > 100) g_CicRef = -1;
    g_CicEsp = CIC_SIN_DATO; g_CicFallos = 0;
    CiclosTope();
    LlenoLeer();
}

static VOID CiclosMirar(LONG Pct)       /* % del medidor.  De 2 en 2, para no contar que vaya y venga un punto */
{
    if (Pct < 0 || Pct > 100) return;
    if (g_CicRef < 0) g_CicRef = Pct;
    else if (Pct <= g_CicRef - 2) { g_CicWin += (ULONG)(g_CicRef - Pct); g_CicRef = Pct; ParamSet(L"CiclosWindows", g_CicWin, FALSE); }
    else if (Pct >= g_CicRef + 2) g_CicRef = Pct;
    else return;
    ParamSet(L"CiclosPct", (ULONG)g_CicRef, FALSE);
}

static NTSTATUS CiclosArchivo(PCWSTR Parte, PCWSTR Nombre, ACCESS_MASK Acceso, ULONG Modo, ULONG Opciones, HANDLE *h)
{
    WCHAR ruta[160]; UNICODE_STRING u; OBJECT_ATTRIBUTES oa; IO_STATUS_BLOCK io;
    if (!NT_SUCCESS(RtlStringCbPrintfW(ruta, sizeof(ruta), L"%ws%ws", Parte, Nombre))) return STATUS_NAME_TOO_LONG;
    RtlInitUnicodeString(&u, ruta);
    InitializeObjectAttributes(&oa, &u, OBJ_CASE_INSENSITIVE | OBJ_KERNEL_HANDLE, NULL, NULL);
    return ZwCreateFile(h, Acceso | SYNCHRONIZE, &oa, &io, NULL, FILE_ATTRIBUTE_NORMAL, FILE_SHARE_READ | FILE_SHARE_WRITE, Modo,
                        FILE_SYNCHRONOUS_IO_NONALERT | FILE_NON_DIRECTORY_FILE | Opciones, NULL, 0);
}

static NTSTATUS CiclosAEsp(ULONG Total)
{
    static UNICODE_STRING clave = RTL_CONSTANT_STRING(L"\\Registry\\Machine\\SYSTEM\\Setup"), valor = RTL_CONSTANT_STRING(L"SystemPartition");
    union { KEY_VALUE_PARTIAL_INFORMATION v; UCHAR b[sizeof(KEY_VALUE_PARTIAL_INFORMATION) + 200]; } d;
    WCHAR parte[90] = { 0 }; CHAR t[28]; OBJECT_ATTRIBUTES oa; IO_STATUS_BLOCK io; HANDLE h; ULONG n;
    LARGE_INTEGER cero; NTSTATUS s;
    InitializeObjectAttributes(&oa, &clave, OBJ_CASE_INSENSITIVE | OBJ_KERNEL_HANDLE, NULL, NULL);
    s = ZwOpenKey(&h, KEY_READ, &oa);
    if (!NT_SUCCESS(s)) return s;
    s = ZwQueryValueKey(h, &valor, KeyValuePartialInformation, &d, sizeof(d), &n);
    ZwClose(h);
    if (!NT_SUCCESS(s)) return s;
    if (d.v.Type != REG_SZ || d.v.DataLength < 4 || d.v.DataLength > sizeof(parte) - sizeof(WCHAR)) return STATUS_OBJECT_TYPE_MISMATCH;
    RtlCopyMemory(parte, d.v.Data, d.v.DataLength);
    s = CiclosArchivo(parte, L"\\EFI\\Microsoft\\Boot\\bootmgfw.efi", FILE_READ_ATTRIBUTES, FILE_OPEN, 0, &h);     /* es la de arranque? */
    if (!NT_SUCCESS(s)) return s;
    ZwClose(h);
    s = CiclosArchivo(parte, L"\\T500-ciclos.txt", FILE_WRITE_DATA, FILE_OPEN_IF, FILE_WRITE_THROUGH, &h);
    if (!NT_SUCCESS(s)) return s;
    (VOID)RtlStringCbPrintfA(t, sizeof(t), "ciclos %07u\r\nlleno %03d\r\n", Total, g_Lleno);      /* siempre 27 letras: se escribe encima */
    cero.QuadPart = 0;
    s = ZwWriteFile(h, NULL, NULL, NULL, &io, t, 27, &cero, NULL);
    ZwClose(h);
    return s;
}

static VOID CiclosMinuto(VOID)
{
    ULONG t; NTSTATUS s;
    if (g_CicAndroid == CIC_SIN_DATO) CiclosLeer();      /* el instalador puede ponerlo con el driver ya en marcha */
    CiclosTope();
    t = CiclosTotal();
    if (g_CicFallos >= 5 || (g_CicEsp != CIC_SIN_DATO && g_CicEsp / 100 == t / 100 && g_LlenoEsp == g_Lleno)) return;
    s = CiclosAEsp(t);
    if (NT_SUCCESS(s)) { g_CicEsp = t; g_LlenoEsp = g_Lleno; g_CicFallos = 0; } else g_CicFallos++;
    HxLog("CARGA: ciclos para la UEFI: %u (por 100), lleno al %d %%, %08X", t, g_Lleno, s);
}

/* ---- final de la carga: al bajar de 300 mA (Android, 150: la ultima hora mete menos del 3 %).  0x1067-68, 16 bits, primero el alto:
 * mA * 32767 / 5000, negativo al cargar; -300 mA = 0xF852 ---- */
#define FIN_ALTO 0xF8
#define FIN_BAJO 0x52
static VOID FinDeCarga(PMIC_STATE *p)
{
    UCHAR a[4] = { 0xEE, 0xEE, 0xEE, 0xEE }, c = 0xEE, b[2] = { 0xEE, 0xEE };
    ULONG st = 0;
    if (!p->ChgrRw || !ParamGet(L"FinDeCarga", 1) || !SpmiRead(p, 0x1067, a, 4)) return;
    (VOID)SpmiRead(p, 0x10C0, &c, 1);
    if (a[0] != FIN_ALTO || a[1] != FIN_BAJO) {
        WRITE_REGISTER_ULONG((volatile ULONG *)(p->ChgrRw + RW_WDATA0), FIN_ALTO | (FIN_BAJO << 8));
        WRITE_REGISTER_ULONG((volatile ULONG *)(p->ChgrRw + RW_CMD), (OP_EXT_WRITEL << 27) | (0x67u << 4) | 1u);        /* 2 bytes */
        for (ULONG t = 0; t < 1000; t++) { st = Rd32(p->ChgrRw, RW_STATUS); if (st & 1) break; KeStallExecutionProcessor(1); }
    }
    (VOID)SpmiRead(p, 0x1067, b, 2);
    HxLog("CARGA: final de la carga a 300 mA: 1067-6A tenia %02X%02X %02X%02X, 10C0=%02X; queda %02X%02X (estado %08X)", a[0], a[1], a[2], a[3], c, b[0], b[1], st);
}

/* ---- casi llena: no cargar (31-dic, pedido por el usuario) ----
 * Al enchufar con menos de un 3 % por debajo de su maximo, o al terminar, la carga se apaga (0x1042 bit 0) y todo va con el cargador.  Vuelve al
 * bajar 3 puntos.  Si termino a 4,10 V por frio o calor, vuelve a cargar cuando se pasa. */
#define ESP_BAJA 3
static BOOLEAN g_Hecha;         /* ha terminado de verdad y sigue enchufada: se ensena 100 % */

static VOID EsperaPon(PMIC_STATE *p, BOOLEAN Si, LONG Pct)
{
    UCHAR v = 0;
    if (Si == g_Espera || !SpmiRead(p, 0x1042, &v, 1)) return;
    if (!g_Pausa && !SpmiWriteCarga(p, 0x1042, (UCHAR)(Si ? v & ~0x01 : v | 0x01))) return;
    g_Espera = Si;
    HxLog("CARGA: %s (medidor %d %%, su maximo %d %%)", !Si ? "se vuelve a cargar" : g_Hecha ? "completa" : "casi llena: no se carga", Pct, g_Lleno);
}

static VOID EsperaMirar(PMIC_STATE *p, BOOLEAN Cable, ULONG Cs, LONG Pct, BOOLEAN Limite, ULONG Ms)
{
    static BOOLEAN dentro, porLimite; static ULONG fuera, hecha; static LONG desde, ref;
    if (!g_SegOk || Pct < 0) return;
    if (!Cable) {
        fuera += Ms;
        if (dentro && fuera >= 3000) { dentro = FALSE; g_Hecha = FALSE; EsperaPon(p, FALSE, Pct); }
        return;
    }
    fuera = 0;
    if (!dentro) {
        dentro = TRUE; porLimite = FALSE; g_Hecha = FALSE; hecha = 0; desde = Pct;
        if (Pct > g_Lleno - ESP_BAJA) { ref = g_Lleno; EsperaPon(p, TRUE, Pct); }
        return;
    }
    if (g_Espera) {
        if (Pct <= ref - ESP_BAJA) { g_Hecha = FALSE; hecha = 0; desde = Pct; EsperaPon(p, FALSE, Pct); }
        return;
    }
    if (Cs != 5 || g_Pausa) { hecha = 0; return; }
    if (Limite) { porLimite = TRUE; hecha = 0; return; }
    if (porLimite) { porLimite = FALSE; CargaOtraVez(p); return; }
    hecha += Ms;
    if (hecha < 3000) return;
    if (desde <= g_Lleno - 5) {                 /* una carga de verdad: aprender donde acaba */
        LONG b = LlenoDe(g_FvMax);
        if (Pct != g_Lleno && Pct >= b - LLENO_MARGEN && Pct <= b + LLENO_MARGEN) { g_Lleno = Pct; ParamSet(L"PctLleno", (ULONG)Pct, FALSE); ParamSet(L"PctLlenoFv", g_FvMax, FALSE); }
    }
    ref = Pct < g_Lleno ? Pct : g_Lleno; g_Hecha = Pct >= g_Lleno - 8;
    EsperaPon(p, TRUE, Pct);
}

static LONG PctVisto(LONG Pct)
{
    LONG v = (Pct * 100 + g_Lleno / 2) / g_Lleno;
    return g_Hecha || v > 100 ? 100 : v;
}
