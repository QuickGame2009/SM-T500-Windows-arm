/*
 * relevo.h - T500Wifi: cambiar de driver sin reiniciar la tablet.  Lo incluye nucleo.c.
 * El modem y la radio solo se pueden arrancar una vez por encendido.  Con Parameters\Relevo = 1, al quitar el driver no se pierden: se desconecta de las
 * redes, deja la radio quieta y guarda en la RAM donde esta cada cosa (colas, memoria, canales).  El siguiente driver lo recoge y sigue.
 * Solo es para hacer pruebas.  La memoria que usa la radio nunca se devuelve a Windows, asi que sigue siendo suya entre uno y otro.
 * El sitio se apunta en la clave Sesion, que Windows olvida al apagar y que solo cambia un administrador.  Si algo no cuadra, no se usa: hay que reiniciar.
 */
#pragma once
#define RELEVO_MAGIA 0x4F56454C45525435ull
#define RELEVO_VERSION 1u
typedef struct { ULONG64 Magia; ULONG Version, Tam, Cosas, Suma; PVOID Yo; } RELEVO;
static FICH *g_FichYo;                          /* donde estaba g_Fich: las transferencias en marcha apuntan dentro */

/* El numero de cada cosa no se cambia nunca.  Nada de lo que hay aqui puede apuntar dentro del driver */
#define VA(n, x) { n, sizeof(x), (PVOID)&(x) }
#define PARTI(n, i) { n, sizeof(g_Parti[0]) - FIELD_OFFSET(PARTIDA, D), (PVOID)&g_Parti[i].D }
static const struct { ULONG Num, Tam; PVOID Donde; } g_Cosas[] = {
    VA(1, g_Apcs), VA(2, g_Smem), VA(3, g_Mutex), VA(4, g_Part), VA(5, g_PartTam), VA(6, g_PartLinea), VA(7, g_Sal), VA(8, g_Ent), VA(9, g_Meta), VA(10, g_MetaTam), VA(11, g_Pas), VA(12, g_EnMarcha),
    VA(20, g_Desc), VA(21, g_TxF), VA(22, g_RxF), VA(23, g_TxL), VA(24, g_RxL), VA(25, g_Fun), VA(26, g_Can), VA(27, g_Hu), VA(28, g_HuN), VA(29, g_Flujo), VA(30, g_Nodo), VA(31, g_Saludo), VA(32, g_Serv),
    VA(33, g_ServN), VA(34, g_Wlfw), VA(35, g_WlfwPuerto),
    PARTI(40, 0), PARTI(41, 1), PARTI(42, 2), PARTI(43, 3), VA(44, g_Rm), VA(45, g_RmFis), VA(46, g_RmCuantas), VA(47, g_Fich), VA(48, g_FichN), VA(49, g_Tftp), VA(50, g_Suelto), VA(51, g_FichYo),
    VA(60, g_MsaLista), VA(61, g_RadioLista), VA(62, g_Chip),
    VA(70, g_W), VA(71, g_Smmu), VA(72, g_Cb), VA(73, g_SmEnt), VA(74, g_Cacho), VA(75, g_CachoN), VA(76, g_RxCacho), VA(77, g_RxCachoN), VA(78, g_Ce), VA(79, g_CeVa), VA(80, g_Rri), VA(81, g_EpWmi), VA(82, g_EpHtt),
    VA(83, g_Seq), VA(84, g_Credito), VA(85, g_CreditoTam), VA(86, g_Serv1), VA(87, g_VerHtt), VA(88, g_Mac), VA(89, g_Rd), VA(90, g_HtCap), VA(91, g_VhtCap), VA(92, g_VhtMcs), VA(93, g_Cadenas), VA(94, g_Bajo2),
    VA(95, g_Alto2), VA(96, g_Bajo5), VA(97, g_Alto5), VA(98, g_RxAn), VA(99, g_RxIdx), VA(100, g_RxB), VA(101, g_TxB), VA(102, g_TxCab), VA(103, g_TxFrag), VA(104, g_TxLibre), VA(105, g_TxLibres), VA(106, g_RxPone),
    VA(110, g_Num),
};
static ULONG RelevoSuma(const UCHAR *P, ULONG N) { ULONG s = 0x1234; for (ULONG i = 0; i < N; i++) s = s * 31 + P[i]; return s; }

/* La radio, sin redes ni nada a medias.  FALSE si no se ha podido */
static BOOLEAN RelevoRecoger(VOID)
{
    ULONG usadas = 0;
    g_Des.Va = g_Dir.Va = FALSE;
    if (g_Esc.Va) { g_Esc.Va = FALSE; }
    BuscarParar(); PuntoCerrar(7);
    for (g_Cual = 2; g_Cual-- > 0; ) if (g_Conectado || g_ApAlta || g_VdevVa) Desconectar(TRUE);
    g_Cual = 0;
    PapelBaja();
    for (const ULONG t0 = Ms(); Vivo() && Ms() - t0 < 3000; Espera(1)) {
        Vuelta();
        usadas = 0; for (ULONG i = 0; i < ARRAYSIZE(g_Tftp); i++) if (g_Tftp[i].Usa) usadas++;
        if (Ms() - t0 > 300 && g_TxLibres == N_ENVIOS && g_Credito >= 1 && !g_PriPaq) break;
    }
    Log("RELEVO: radio recogida: %u huecos, %d creditos, %u ficheros a medias%s%s", g_TxLibres, g_Credito, usadas, g_PriPaq ? ", QUEDAN MENSAJES" : "", Vivo() ? "" : ", LA RADIO NO CONTESTA");
    return Vivo() && g_Wlfw && g_TxLibres == N_ENVIOS && g_Credito >= 1 && !g_PriPaq;
}
static HANDLE RelevoClave(VOID)
{
    UNICODE_STRING us = RTL_CONSTANT_STRING(L"\\Registry\\Machine\\SYSTEM\\CurrentControlSet\\Services\\" FW_SESION L"\\Sesion"); OBJECT_ATTRIBUTES oa; HANDLE h;
    InitializeObjectAttributes(&oa, &us, OBJ_KERNEL_HANDLE | OBJ_CASE_INSENSITIVE, NULL, NULL);
    return NT_SUCCESS(ZwOpenKey(&h, KEY_READ | KEY_WRITE, &oa)) ? h : NULL;
}
static VOID RelevoDejar(VOID)
{
    UNICODE_STRING us = RTL_CONSTANT_STRING(L"Relevo"); HANDLE h = RelevoClave(); ULONG tam = sizeof(RELEVO), o = sizeof(RELEVO); PUCHAR b; RELEVO *r; ULONG64 d; NTSTATUS st;
    if (!h) { Log("RELEVO: no esta la clave de sesion"); return; }
    g_FichYo = g_Fich;
    for (ULONG i = 0; i < ARRAYSIZE(g_Cosas); i++) tam += 8 + g_Cosas[i].Tam;
    b = (PUCHAR)ExAllocatePool2(POOL_FLAG_NON_PAGED, tam, ETIQ);
    if (!b) { ZwClose(h); return; }
    for (ULONG i = 0; i < ARRAYSIZE(g_Cosas); i++) { RtlCopyMemory(b + o, &g_Cosas[i].Num, 4); RtlCopyMemory(b + o + 4, &g_Cosas[i].Tam, 4); RtlCopyMemory(b + o + 8, g_Cosas[i].Donde, g_Cosas[i].Tam); o += 8 + g_Cosas[i].Tam; }
    r = (RELEVO *)b; r->Version = RELEVO_VERSION; r->Tam = tam; r->Cosas = ARRAYSIZE(g_Cosas); r->Suma = RelevoSuma(b + sizeof(RELEVO), tam - sizeof(RELEVO)); r->Yo = b; r->Magia = RELEVO_MAGIA;
    d = (ULONG64)b;
    st = ZwSetValueKey(h, &us, 0, REG_QWORD, &d, sizeof(d));
    ZwClose(h);
    if (!NT_SUCCESS(st)) { ExFreePoolWithTag(b, ETIQ); Log("RELEVO: no se puede apuntar (%08X)", st); return; }
    Log("RELEVO: la radio queda en marcha para el siguiente driver (%u KB)", tam >> 10);
}
/* TRUE si habia una radio en marcha y ya es nuestra */
static BOOLEAN RelevoCoger(VOID)
{
    UNICODE_STRING us = RTL_CONSTANT_STRING(L"Relevo"); HANDLE h = RelevoClave(); UCHAR v[sizeof(KEY_VALUE_PARTIAL_INFORMATION) + 16]; KEY_VALUE_PARTIAL_INFORMATION *i = (KEY_VALUE_PARTIAL_INFORMATION *)v;
    ULONG n = 0, o; ULONG64 d = 0; RELEVO *r; PUCHAR b; BOOLEAN ok; const UCHAR *s[ARRAYSIZE(g_Cosas)] = { 0 };
    if (!h) return FALSE;
    if (NT_SUCCESS(ZwQueryValueKey(h, &us, KeyValuePartialInformation, v, sizeof(v), &n)) && i->DataLength == 8) RtlCopyMemory(&d, i->Data, 8);
    if (d) (VOID)ZwDeleteValueKey(h, &us);      /* vale una vez */
    ZwClose(h);
    if (!d) return FALSE;
    b = (PUCHAR)d; r = (RELEVO *)b;
    if (!MmIsAddressValid(b) || !MmIsAddressValid(b + sizeof(RELEVO) - 1) || r->Magia != RELEVO_MAGIA || r->Yo != b || r->Version != RELEVO_VERSION || r->Tam < sizeof(RELEVO) || r->Tam > 0x100000) { Log("RELEVO: lo apuntado no vale"); return FALSE; }
    ok = RelevoSuma(b + sizeof(RELEVO), r->Tam - sizeof(RELEVO)) == r->Suma;
    for (o = sizeof(RELEVO); ok && o + 8 <= r->Tam; ) {
        ULONG num, t; RtlCopyMemory(&num, b + o, 4); RtlCopyMemory(&t, b + o + 4, 4);
        if (t > r->Tam - o - 8) { ok = FALSE; break; }
        for (ULONG k = 0; k < ARRAYSIZE(g_Cosas); k++) if (g_Cosas[k].Num == num) { if (g_Cosas[k].Tam == t) s[k] = b + o + 8; else Log("RELEVO: la cosa %u mide %u y aqui %u", num, t, g_Cosas[k].Tam); }
        o += 8 + t;
    }
    for (ULONG k = 0; k < ARRAYSIZE(g_Cosas); k++) if (!s[k]) { if (ok) Log("RELEVO: falta la cosa %u", g_Cosas[k].Num); ok = FALSE; }       /* todo o nada */
    if (ok) {
        for (ULONG k = 0; k < ARRAYSIZE(g_Cosas); k++) RtlCopyMemory(g_Cosas[k].Donde, s[k], g_Cosas[k].Tam);
        for (ULONG k = 0; k < ARRAYSIZE(g_Tftp); k++) if (g_Tftp[k].F) g_Tftp[k].F = g_Fich + (g_Tftp[k].F - g_FichYo);
        RtlZeroMemory(g_TxVan, sizeof(g_TxVan));
    }
    r->Magia = 0; ExFreePoolWithTag(b, ETIQ);
    Log("RELEVO: %s", ok ? "seguimos con la radio que ya estaba en marcha" : "no cuadra con este driver: hay que reiniciar");
    return ok;
}
