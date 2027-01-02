/*
 * nucleo.c - T500Wifi: el modem (MPSS) y la radio del SM-T500.  La tablet no tiene telefono, pero el Wi-Fi corre dentro del modem.
 *
 *   ../../T500Dsp/src/fw.h, smem.h   arrancarlo (TrustZone) y memoria compartida: lo mismo que con el ADSP
 *   qrtr.h                           canal de mensajes
 *   ficheros.h, disco.h              lo que el modem nos pide: sus ajustes, ficheros y donde esta cada servicio
 *   wlfw.h                           despertar la radio
 *   radio.h                          sus colas y sus mensajes
 *   redes.h                          buscar redes y conectarse
 *   wdi.h                            las ordenes de Windows, que llegan por red.cpp (interfaz.h)
 *
 *   directo.h                        Wi-Fi Direct: buscar aparatos, emparejarse y entrar en un grupo (Parameters\Directa = 1)
 *   gps.h                            la posicion: la da el modem (Parameters\Gps = segundos, prueba)
 *   relevo.h                         pasar la radio en marcha al siguiente driver, para no reiniciar (Parameters\Relevo = 1)
 *
 * Un solo hilo.  El modem solo se puede arrancar una vez por encendido.
 * Parameters\Hecho: 0 en marcha, 2 fallo, 4 la radio va.  Paso: por donde iba.  Fallos: con 2 cuelgues seguidos no se vuelve a arrancar.  Ahorro: 0 = la radio siempre despierta.
 * Particiones de ajustes (IMEI, calibracion): SOLO SE LEEN, a una copia en RAM.  Registro: C:\Windows\T500Wifi.log
 */
#include <ntddk.h>
#include <wdf.h>
#include <ntstrsafe.h>
#define T500_LOG L"\\SystemRoot\\T500Wifi.log"
#define FW_SESION     L"T500Wifi"
#define T500_LOG_OPC FILE_WRITE_THROUGH
#include "../../common/t500log.h"
#define T500RPM_CON_RECURSOS
#include "../../common/t500rpm.h"
#include "../../common/t500scm.h"

DRIVER_INITIALIZE DriverEntry;
#define R32(b, o)     READ_REGISTER_ULONG((volatile ULONG *)((b) + (o)))
#define W32(b, o, v)  WRITE_REGISTER_ULONG((volatile ULONG *)((b) + (o)), (v))
#define Dsb()         __dsb(_ARM64_BARRIER_SY)
#define CacheLinea(a) __sys(0x1BF1 /* dc civac */, (__int64)(a))
static PUCHAR g_Apcs;                   /* avisos a los otros procesadores: 0x0F111000 + 8 */

#define QUIEN         "modem"           /* para smem.h y fw.h */
#define ADSP_HOST     1
#define DE_ADSP       435
#define A_ADSP        428
#define SMEM_FALLO    421
#define AVISO_SMP2P   (1u << 14)
#define AVISO_GLINK   (1u << 12)
#define FW_NOMBRE     L"modem"
#define FW_CARPETA    L"\\SystemRoot\\T500Wifi\\"
#define PAS_ADSP      4
#define FW_FIS        0x4AB00000ull     /* modem_region del DT; la UEFI la deja reservada */
#define FW_TAM        0x6900000u

#include "../../T500Dsp/src/smem.h"
#include "../../T500Dsp/src/fw.h"
#define CON_RADIO
static KEVENT g_Fin;
#include "qrtr.h"
#include "ficheros.h"
#include "disco.h"
#include "wlfw.h"
#include "../../common/t500smmu.h"
#include "radio.h"
#include "redes.h"
#include "interfaz.h"
#include "wdi.h"
#include "relevo.h"

static PUCHAR Mapa(ULONG64 Fis, ULONG Tam, ULONG Cache)
{
    PHYSICAL_ADDRESS pa; pa.QuadPart = Fis;
    return (PUCHAR)MmMapIoSpaceEx(pa, Tam, PAGE_READWRITE | Cache);
}

static PKTHREAD g_Hilo;

static ULONG ParamLee(PCWSTR Nombre, ULONG Defecto)
{
    WDFKEY k; ULONG v = Defecto; UNICODE_STRING n;
    RtlInitUnicodeString(&n, Nombre);
    if (NT_SUCCESS(WdfDriverOpenParametersRegistryKey(WdfGetDriver(), KEY_READ, WDF_NO_OBJECT_ATTRIBUTES, &k))) {
        if (!NT_SUCCESS(WdfRegistryQueryULong(k, &n, &v))) v = Defecto;
        WdfRegistryClose(k);
    }
    return v;
}
static BOOLEAN ParamPon(PCWSTR Nombre, ULONG V)
{
    WDFKEY k; UNICODE_STRING n; NTSTATUS st;
    RtlInitUnicodeString(&n, Nombre);
    st = WdfDriverOpenParametersRegistryKey(WdfGetDriver(), KEY_READ | KEY_WRITE, WDF_NO_OBJECT_ATTRIBUTES, &k);
    if (!NT_SUCCESS(st)) { Log("registro: %ws no se abre (%08X)", Nombre, st); return FALSE; }
    st = WdfRegistryAssignULong(k, &n, V);
    if (NT_SUCCESS(st)) st = ZwFlushKey(WdfRegistryWdmGetHandle(k));
    WdfRegistryClose(k);
    if (!NT_SUCCESS(st)) Log("registro: %ws no se guarda (%08X)", Nombre, st);
    return NT_SUCCESS(st);
}
static BOOLEAN Paso(ULONG N, PCSTR Que)
{
    if (KeReadStateEvent(&g_Fin)) return FALSE;
    Log("---- %u. %s", N, Que);
    return ParamPon(L"Paso", N);
}
#include "gps.h"

/* La memoria que se comparte con el modem para sus ajustes: 2 MB, mas 4 KB libres a cada lado.  Se le pide a TrustZone que deje entrar al modem.
 * No se devuelve nunca a Windows: el modem puede seguir usandola hasta que se apague la tablet. */
static PUCHAR g_RmPedida;
static VOID MemoriaPedir(VOID)                  /* cuanto antes: con la tablet encendida un rato, a Windows le cuesta encontrar 2 MB seguidos */
{
    PHYSICAL_ADDRESS cero, alto;
    cero.QuadPart = 0; alto.QuadPart = 0xFFFFFFFF;
    if (!g_RmPedida && !g_Rm) g_RmPedida = (PUCHAR)MmAllocateContiguousMemorySpecifyCache(RM_TAM + 0x2000, cero, alto, cero, MmWriteCombined);
}
static BOOLEAN MemoriaCompartida(VOID)
{
    typedef struct { ULONG64 Dir, Tam; } ZONA; typedef struct { ULONG Vm, Perm; ULONG64 Ctx; ULONG CtxTam, Res; } QUIEN_ENTRA;
    PHYSICAL_ADDRESS cero, alto; PUCHAR m, a; ULONG64 res = 0, af; LONG e = -1;
    if (g_Rm) return TRUE;
    cero.QuadPart = 0; alto.QuadPart = 0xFFFFFFFF;
    for (ULONG v = 0; MemoriaPedir(), !g_RmPedida && v < 20 && !KeReadStateEvent(&g_Fin); v++) { if (!v) Log("todavia no hay 2 MB seguidos: se reintenta"); Espera(250); }
    m = g_RmPedida; g_RmPedida = NULL;
    a = (PUCHAR)MmAllocateContiguousMemorySpecifyCache(0x1000, cero, alto, cero, MmWriteCombined);
    if (!m || !a) { Log("sin memoria para compartir con el modem"); if (m) MmFreeContiguousMemory(m); if (a) MmFreeContiguousMemory(a); return FALSE; }
    RtlZeroMemory(m, RM_TAM + 0x2000);
    af = (ULONG64)MmGetPhysicalAddress(a).QuadPart;
    for (ULONG v = 0; v < 2; v++) {             /* 3 = nosotros, 15 = modem, 43 = posicion (Android tambien la deja entrar; si no se puede, sin ella) */
        const ULONG n = v ? 2 : 3; ZONA *z = (ZONA *)a; ULONG *de = (ULONG *)(a + 0x100); QUIEN_ENTRA *q = (QUIEN_ENTRA *)(a + 0x200); ULONG64 *mas = (ULONG64 *)(a + 0x400);
        RtlZeroMemory(a, 0x1000);
        z->Dir = (ULONG64)MmGetPhysicalAddress(m).QuadPart + 0x1000; z->Tam = RM_TAM; de[0] = 3;
        q[0].Vm = 3; q[1].Vm = 15; q[2].Vm = 43; q[0].Perm = q[1].Perm = q[2].Perm = 6;    /* leer y escribir */
        mas[0] = 4; mas[1] = af + 0x200; mas[2] = n * sizeof(QUIEN_ENTRA); mas[3] = 0;     /* del cuarto argumento en adelante */
        Dsb();
        e = Scm4(SCM_FN(SVC_MP, 0x16), 0x1117, af, sizeof(ZONA), af + 0x100, af + 0x400, &res);
        Log("TZ: compartir memoria con el modem (%u): %d, %d", n, e, (LONG)res);
        if (e == 0 && res == 0) break;
    }
    MmFreeContiguousMemory(a);
    if (e != 0 || res != 0) return FALSE;       /* y m se queda como esta: no se sabe de quien es */
    g_Rm = m + 0x1000; g_RmFis = (ULONG64)MmGetPhysicalAddress(m).QuadPart + 0x1000;
    Log("memoria compartida con el modem: %llX", g_RmFis);
    return TRUE;
}

static BOOLEAN Alimentar(VOID)
{
    static const struct { ULONG Id, Uv; } l[] = { { 8, 640000 }, { 16, 1800000 }, { 17, 1304000 }, { 23, 3304000 } };       /* las del DT de la tablet para el Wi-Fi */
    NTSTATUS st = STATUS_DEVICE_NOT_READY;
    for (ULONG i = 0; i < 150 && !KeReadStateEvent(&g_Fin); i++) { st = RpmRecurso(0x78637772 /* rwcx */, 0, VLVL, 384); if (st != STATUS_DEVICE_NOT_READY) break; Espera(200); }       /* al encender, T500Rpm puede tardar */
    Log("RPM: VDD_CX: %08X", st);
    if (!NT_SUCCESS(st)) return FALSE;
    for (ULONG i = 0; i < ARRAYSIZE(l); i++) {
        st = RpmLdo(l[i].Id | T500RPM_FIJO, TRUE, l[i].Uv, 0);
        Log("RPM: L%u a %u mV: %08X", l[i].Id, l[i].Uv / 1000, st);
        if (!NT_SUCCESS(st)) return FALSE;
    }
    return TRUE;
}

static BOOLEAN Preparar(VOID)
{
    if (!Paso(1, "copiar a la RAM los ajustes del modem (solo leer)") || !DiscoAjustes()) return FALSE;
    if (!Paso(2, "memoria compartida")) return FALSE;
    g_Apcs = Mapa(0x0F111000ull, 0x1000, PAGE_NOCACHE);
    g_Smem = Mapa(SMEM_FIS, SMEM_TAM, PAGE_WRITECOMBINE);
    g_Mutex = Mapa(MUTEX_FIS, 0x1000, PAGE_NOCACHE);
    if (!g_Apcs || !g_Smem || !g_Mutex || !SmemAbrir()) return FALSE;
    if (!Paso(3, "dejar entrar al modem en su memoria") || !FwEstreno() || !MemoriaCompartida()) return FALSE;
    if (!Paso(4, "alimentacion") || !Alimentar()) return FALSE;
    if (!Smp2pPreparar()) return FALSE;
    if (!Paso(5, "arrancar el modem") || !FwArrancar()) return FALSE;
    return Paso(6, "hablar con el modem");
}

KEVENT g_Trabajo;
volatile ULONG64 g_Cuenta[6];
volatile BOOLEAN g_Denso, g_PantallaFuera;
volatile USHORT g_PAparato = SIN_PUERTO, g_PPapel = SIN_PUERTO; UCHAR g_DirPapel[6], g_DirAparato[6]; volatile LONG g_Llegan; ULONG g_Dicho[400], g_Variante; static ULONG g_Ensayo; static BOOLEAN g_ConDirecto; volatile LONG g_Buscadas;
volatile ULONG g_Prisa;
static PVOID g_AvisoPantalla;
static NTSTATUS PantallaCambia(LPCGUID G, PVOID V, ULONG N, PVOID C)
{
    UNREFERENCED_PARAMETER(G); UNREFERENCED_PARAMETER(C);
    if (N >= 4) { const BOOLEAN fuera = *(ULONG *)V == 0; if (fuera != g_PantallaFuera) { g_PantallaFuera = fuera; Log("pantalla %s", fuera ? "apagada" : "encendida"); } }
    return STATUS_SUCCESS;
}
/* Cada minuto, cuantas veces nos despertamos: es lo que gasta con la tablet quieta */
static VOID ReposoContar(BOOLEAN Fino)
{
    static ULONG t0, v, f, dichos; const ULONG a = Ms();
    v++; if (Fino) f++;
    if (!t0) t0 = a;
    if (a - t0 < 60000) return;
    if (dichos++ < 10) Log("REPOSO: %u vueltas por segundo (%u con prisa), ahorro %u, la radio %s, pantalla %s", v * 1000 / (a - t0), f * 1000 / (a - t0), g_Ahorro, !g_Conectado ? "sin red" : g_SiestaVa ? "duerme" : "despierta", g_PantallaFuera ? "apagada" : "encendida");
    t0 = a; v = f = 0;
}
static KEVENT g_Sabida;                         /* ya se sabe la direccion de la tarjeta (o que no va a haber) */
static UCHAR g_MacVieja[6];
static ULONG g_FallosVa;

static BOOLEAN MacBuena(const UCHAR *M) { return !(M[0] & 1) && (M[0] | M[1] | M[2] | M[3] | M[4] | M[5]); }

static BOOLEAN Encender(VOID)
{
    if (!Paso(7, "despertar la radio") || !RadioDespertar()) return FALSE;
    g_W = Mapa(WLAN_FIS, WLAN_TAM, PAGE_NOCACHE); g_Smmu = Mapa(SMMU_FIS, SMMU_TAM, PAGE_NOCACHE);
    if (!g_W || !g_Smmu || !Paso(8, "colas y mensajes de la radio") || !RadioArrancar()) return FALSE;
    Log("direccion: %02X:%02X:%02X:..:%02X", g_Mac[0], g_Mac[1], g_Mac[2], g_Mac[5]);
    if (MacBuena(g_MacVieja)) RtlCopyMemory(g_Mac, g_MacVieja, 6);          /* la que ya le dijimos a Windows */
    else if (!MacBuena(g_Mac)) { const ULONG64 t = (ULONG64)KeQueryPerformanceCounter(NULL).QuadPart * 0x9E3779B97F4A7C15ull; g_Mac[0] = 0x02; RtlCopyMemory(g_Mac + 1, &t, 5); Log("la radio no tiene direccion: se inventa una"); }
    return Paso(9, "canales") && RadioPreparar();
}
static VOID OrdenesDecir(VOID) { static LONG van; const LONG n = min(g_Llegan, (LONG)ARRAYSIZE(g_Dicho)); while (van < n && g_Dicho[van]) { Log("WDI: llego la orden %u, puerto %u", g_Dicho[van] >> 16, g_Dicho[van] & 0xFFFF); van++; } }
/* Parameters\Ensayo = n: esta vez, sin radio; solo se ve como reacciona Windows a la variante n - 1 (0 = sin Wi-Fi Direct).  Lo usa ensayo.ps1 */
static VOID Ensayar(VOID)
{
    ULONG antes = ~0u;
    Log("ENSAYO: variante %u, sin encender la radio", g_Ensayo - 1);
    while (!KeReadStateEvent(&g_Fin)) {
        const ULONG ahora = (g_PAparato != SIN_PUERTO ? 1u << 30 : 0) | (g_PPapel != SIN_PUERTO ? 1u << 29 : 0) | (min((ULONG)g_Buscadas, 255) << 16) | min((ULONG)g_Llegan, 0xFFFF);
        RedSinRadio(); OrdenesDecir();
        if (ahora != antes) { antes = ahora; ParamPon(L"EnsayoVisto", ahora); }
        Espera(50);
    }
    Log("ENSAYO: fin, %u ordenes, %u busquedas, pieza %X, papel %X", (ULONG)g_Llegan, (ULONG)g_Buscadas, g_PAparato, g_PPapel);
}
static VOID Hilo(PVOID C)
{
    GROUP_AFFINITY una = { 0 }, antes; LARGE_INTEGER d; ULONG estado = 0, t0, lista = 0, intento = 0, vueltas = 0, leido = 0; BOOLEAN caido = FALSE, fino = FALSE, version = FALSE, bien = FALSE, relevo; PVOID que[3] = { &g_Fin, &g_Trabajo, NULL };
    /* reloj fino solo para este hilo: salta a su hora sin poner a toda la tablet a 1000 avisos por segundo, ni esperar al siguiente (hasta 15 ms) */
    PEX_TIMER reloj = ExAllocateTimer(NULL, NULL, EX_TIMER_HIGH_RESOLUTION);
    UNREFERENCED_PARAMETER(C);
    que[2] = reloj; g_Cerrando = FALSE;
    if (g_Ensayo) { if (reloj) ExDeleteTimer(reloj, TRUE, TRUE, NULL); Ensayar(); PsTerminateSystemThread(STATUS_SUCCESS); }
    relevo = RelevoCoger();
    if (!relevo) MemoriaPedir();
    /* al encender la tablet, sin prisa: que arranquen antes el sonido y lo demas, que tambien usan TrustZone */
    { const ULONGLONG yo = KeQueryInterruptTime();       /* y si el encendido ha ido lento y ya han pasado, 4 s desde que nos cargan: antes arrancabamos a la vez que el ADSP */
      while (!KeReadStateEvent(&g_Fin) && (KeQueryInterruptTime() < 250000000ull || (yo < 900000000ull && KeQueryInterruptTime() - yo < 40000000ull))) { RedSinRadio(); Espera(100); } }
    /* al encender, durante un rato Windows no deja guardar en el registro: sin poder apuntar el intento no se arranca, asi que se espera */
    for (ULONG v = 0; !(bien = ParamPon(L"Fallos", g_FallosVa)) && v < 60 && !KeReadStateEvent(&g_Fin); v++) for (ULONG k = 0; k < 10; k++) { RedSinRadio(); Espera(100); }
    una.Mask = 1;
    KeSetSystemGroupAffinityThread(&una, &antes);
    bien = bien && (relevo || Preparar());
    KeRevertToUserGroupAffinityThread(&antes);
    if (bien) { ExSetTimerResolution(10000, TRUE); fino = TRUE; KeSetPriorityThread(KeGetCurrentThread(), 20); }
    else { if (g_RmPedida) { MmFreeContiguousMemory(g_RmPedida); g_RmPedida = NULL; } Log("==== no se ha llegado a arrancar"); ParamPon(L"Paso", 0); ParamPon(L"Hecho", 2); KeSetEvent(&g_Sabida, 0, FALSE); }
    { static const GUID pantalla = { 0x6fe69556, 0x704a, 0x47a0, { 0x8f, 0x24, 0xc2, 0x8d, 0x93, 0x6f, 0xda, 0x47 } }; if (!NT_SUCCESS(PoRegisterPowerSettingCallback(NULL, &pantalla, PantallaCambia, NULL, &g_AvisoPantalla))) g_AvisoPantalla = NULL; }
    g_Ahorro = ParamLee(L"Ahorro", 1);
    if (bien && relevo) {                       /* ya estaba todo en marcha: solo falta volver a mirar y decirselo a Windows */
        version = TRUE; intento = 1; estado = Smp2pEstado(); caido = (estado & B_FATAL) != 0;
        if (caido) { Log("==== la radio estaba caida: hay que reiniciar"); ParamPon(L"Hecho", 2); }
        else { g_Lista = TRUE; g_Meneo = Ms(); BusquedaNuestra(); ParamPon(L"Hecho", 4); Log("==== RADIO LISTA por relevo"); }
        ParamPon(L"Paso", 0); KeSetEvent(&g_Sabida, 0, FALSE);
    }
    GpsAbrir();
    for (t0 = Ms(); ; vueltas++) {
        const BOOLEAN todo = !g_Denso || !(vueltas & 7);        /* con mucho trafico, lo que casi nunca cambia se mira una de cada ocho */
        const ULONG64 antes7 = g_Cuenta[0] + g_Cuenta[1]; const LONGLONG q0 = KeQueryPerformanceCounter(NULL).QuadPart;
        const ULONG va = Ms() - t0, e = !bien ? 0 : todo ? Smp2pEstado() : estado; BOOLEAN movida = TRUE;
        if (e != estado) { Log("SMP2P: estado %X a los %u ms", e, va); estado = e; if ((e & B_FATAL) && !caido) { caido = TRUE; PorQueCayo(); } }
        if (bien && !caido && !g_Can.Roto) {
            if (!version && ((e & B_LISTO) || va > 10000)) { version = TRUE; if (!GlinkPreparar() || !TxOrden(G_VER, 1, g_Fun)) { Log("GLINK: no se puede preparar"); g_Can.Roto = TRUE; } }
            if (version) { if (todo) { RxTodo(); QrtrAtender(); } if (g_Lista) RadioMirar(todo); }
        }
        if (bien && !intento && (g_Wlfw || caido || g_Can.Roto || va > 60000)) {
            intento = 1;
            if (g_Wlfw && !caido && !g_Can.Roto && Encender()) {
                ParamPon(L"Mac1", g_Mac[0] | (g_Mac[1] << 8) | (g_Mac[2] << 16)); ParamPon(L"Mac2", g_Mac[3] | (g_Mac[4] << 8) | (g_Mac[5] << 16));
                g_Lista = TRUE; g_Meneo = Ms(); BusquedaNuestra(); ParamPon(L"Hecho", 4); Log("==== RADIO LISTA a los %u ms", Ms() - t0);
            } else { ParamPon(L"Hecho", 2); Log("==== la radio no arranca"); }
            ParamPon(L"Paso", 0);
            KeSetEvent(&g_Sabida, 0, FALSE);
        }
        /* La radio lleva 10 s bien (o minuto y medio sin ella): la proxima vez se arranca igual.  Antes, siempre minuto y medio, y dos encendidos cortos
           seguidos la dejaban apagada: al apagar, Windows no llama a NucleoApagar (29-dic) */
        if (g_Lista && !lista) lista = Ms();
        if (intento == 1 && ((g_Lista && !caido && Ms() - lista > 10000) || Ms() - t0 > 90000)) { intento = 2; ParamPon(L"Fallos", 0); }
        /* Con Wi-Fi Direct puesto y sin cuelgues.  Si Windows no ha creado la pieza, o no pide ni una busqueda, el Wi-Fi normal no va: se quita para el siguiente encendido */
        if (intento == 2 && g_ConDirecto && g_Lista && Ms() - lista > 45000) {
            const BOOLEAN va2 = g_PAparato != SIN_PUERTO && (g_Buscadas || !g_Encendida);
            intento = 3; ParamPon(L"DirectaVa", 0);
            if (!va2) ParamPon(L"Directa", 0);
            Log("DIRECTO: %s (pieza %X, %u busquedas)", va2 ? "Windows lo usa bien" : "Windows no lo usa: quitado, el siguiente encendido va como siempre", g_PAparato, (ULONG)g_Buscadas);
        }
        if (g_Lista || !bien || intento) movida = RedVuelta(); else RedSinRadio();
        { const BOOLEAN quiere = movida && (!reloj || !g_Ahorro); if (quiere != fino) { ExSetTimerResolution(quiere ? 10000 : 0, quiere); fino = quiere; } }
        /* con mucho trafico se deja juntar: caben 1023 paquetes y en 2 ms no llegan ni cien.  Asi Windows los recibe en tandas y los une */
        g_Denso = g_Cuenta[0] + g_Cuenta[1] - antes7 >= 8;
        g_Ocupado += KeQueryPerformanceCounter(NULL).QuadPart - q0; g_Vueltas++;
        OrdenesDecir();
        if (!g_Denso && Ms() - leido > 5000) { leido = Ms(); g_Ahorro = ParamLee(L"Ahorro", 1); if (ParamLee(L"Directo", 0)) { ParamPon(L"Directo", 0); DirectoEmpezar(); } { const ULONG s = ParamLee(L"Gps", 0); if (s) { ParamPon(L"Gps", 0); if (g_Gps.Prueba) g_Gps.Dura = 0; else if (g_Lista && !caido) GpsEmpezar(s); } } }
        GpsVuelta(bien && g_Lista && !caido && !g_Can.Roto);
        ReposoContar(movida);
        d.QuadPart = -10000ll * RedRitmo(movida);
        if (movida && !fino) {
            ExSetTimer(reloj, d.QuadPart, 0, NULL);
            LARGE_INTEGER tope; NTSTATUS st; static ULONG falla; tope.QuadPart = -500000;       /* por si no saltara */
            st = KeWaitForMultipleObjects(3, que, WaitAny, Executive, KernelMode, FALSE, &tope, NULL);
            if (st == STATUS_WAIT_0) break;
            if (st == STATUS_TIMEOUT && ++falla == 20) { Log("el reloj fino no salta: se usa el de siempre"); ExDeleteTimer(reloj, TRUE, TRUE, NULL); reloj = NULL; }
        } else if (KeWaitForMultipleObjects(2, que, WaitAny, Executive, KernelMode, FALSE, &d, NULL) == STATUS_WAIT_0) break;
    }
    if (reloj) ExDeleteTimer(reloj, TRUE, TRUE, NULL);
    if (g_AvisoPantalla) { PoUnregisterPowerSettingCallback(g_AvisoPantalla); g_AvisoPantalla = NULL; }
    if (!caido && !g_Can.Roto) GpsFin(4);
    GpsCerrar();
    if (g_Lista && !caido && ParamLee(L"Relevo", 0)) { g_Cerrando = TRUE; if (RelevoRecoger()) RelevoDejar(); g_Cerrando = FALSE; g_Lista = FALSE; }
    if (g_Lista) { BusquedaFin(0); g_Lista = FALSE; }
    if (fino) ExSetTimerResolution(0, FALSE);
    ParamPon(L"Paso", 0); ParamPon(L"Fallos", 0); if (g_ConDirecto) ParamPon(L"DirectaVa", 0);       /* se para por las buenas */
    Log("==== se deja de atender a la radio (salen %u, llegan %u)", (ULONG)g_Cuenta[0], (ULONG)g_Cuenta[1]);
    PsTerminateSystemThread(STATUS_SUCCESS);
}

/* El registro crece con cada encendido: pasados 300 KB se empieza de cero */
static VOID LogRecorta(VOID)
{
    UNICODE_STRING us = RTL_CONSTANT_STRING(T500_LOG); OBJECT_ATTRIBUTES oa; IO_STATUS_BLOCK io; HANDLE h; FILE_STANDARD_INFORMATION t; FILE_END_OF_FILE_INFORMATION fin;
    InitializeObjectAttributes(&oa, &us, OBJ_KERNEL_HANDLE | OBJ_CASE_INSENSITIVE, NULL, NULL);
    if (!NT_SUCCESS(ZwCreateFile(&h, FILE_WRITE_DATA | FILE_READ_ATTRIBUTES | SYNCHRONIZE, &oa, &io, NULL, FILE_ATTRIBUTE_NORMAL, FILE_SHARE_READ, FILE_OPEN, FILE_SYNCHRONOUS_IO_NONALERT, NULL, 0))) return;
    fin.EndOfFile.QuadPart = 0;
    if (NT_SUCCESS(ZwQueryInformationFile(h, &io, &t, sizeof(t), FileStandardInformation)) && t.EndOfFile.QuadPart > 300 * 1024) (VOID)ZwSetInformationFile(h, &io, &fin, sizeof(fin), FileEndOfFileInformation);
    ZwClose(h);
}
NTSTATUS NucleoEmpezar(UCHAR Mac[6])
{
    HANDLE h; OBJECT_ATTRIBUTES oa; ULONG a, b, f; NTSTATUS st; LARGE_INTEGER d;
    static BOOLEAN ya;
    if (g_Hilo) return STATUS_SUCCESS;
    if (!ya) { ya = TRUE; KeInitializeEvent(&g_Fin, NotificationEvent, FALSE); KeInitializeEvent(&g_Trabajo, SynchronizationEvent, FALSE); KeInitializeEvent(&g_Sabida, NotificationEvent, FALSE); }
    LogRecorta(); Log("======== T500Wifi");
    g_Ensayo = ParamLee(L"Ensayo", 0);
    if (g_Ensayo) { ParamPon(L"EnsayoVisto", 0); ParamPon(L"Ensayo", 0); }      /* vale una vez: pase lo que pase, la siguiente es de verdad */
    f = ParamLee(L"Fallos", 0);
    if (f >= 2) { Log("se ha colgado %u veces seguidas al arrancar (paso %u): no se vuelve a intentar hasta instalarlo otra vez", f, ParamLee(L"Paso", 0)); return STATUS_UNSUCCESSFUL; }
    g_FallosVa = f + 1;                         /* lo apunta el hilo, justo antes de arrancar */
    ParamPon(L"Hecho", 0);
    a = ParamLee(L"Mac1", 0); b = ParamLee(L"Mac2", 0);
    g_MacVieja[0] = (UCHAR)a; g_MacVieja[1] = (UCHAR)(a >> 8); g_MacVieja[2] = (UCHAR)(a >> 16); g_MacVieja[3] = (UCHAR)b; g_MacVieja[4] = (UCHAR)(b >> 8); g_MacVieja[5] = (UCHAR)(b >> 16);
    KeClearEvent(&g_Fin); KeClearEvent(&g_Sabida);
    InitializeObjectAttributes(&oa, NULL, OBJ_KERNEL_HANDLE, NULL, NULL);
    st = PsCreateSystemThread(&h, THREAD_ALL_ACCESS, &oa, NULL, NULL, Hilo, NULL);
    if (!NT_SUCCESS(st)) return st;
    ObReferenceObjectByHandle(h, THREAD_ALL_ACCESS, *PsThreadType, KernelMode, (PVOID *)&g_Hilo, NULL);
    ZwClose(h);
    if (MacBuena(g_MacVieja)) { RtlCopyMemory(Mac, g_MacVieja, 6); return STATUS_SUCCESS; }     /* no se hace esperar a Windows */
    d.QuadPart = -120ll * 10000000;
    KeWaitForSingleObject(&g_Sabida, Executive, KernelMode, FALSE, &d);
    if (!g_Lista) { Log("la primera vez no ha salido: no se da de alta la tarjeta"); NucleoParar(); return STATUS_UNSUCCESSFUL; }
    RtlCopyMemory(Mac, g_Mac, 6);
    return STATUS_SUCCESS;
}
VOID NucleoParar(VOID)
{
    if (!g_Hilo) return;
    KeSetEvent(&g_Fin, 0, FALSE);
    KeWaitForSingleObject(g_Hilo, Executive, KernelMode, FALSE, NULL);
    ObDereferenceObject(g_Hilo); g_Hilo = NULL;
}
BOOLEAN NucleoRelevo(VOID) { return ParamLee(L"Relevo", 0) != 0; }
VOID NucleoApagar(VOID) { ParamPon(L"Fallos", 0); }     /* la tablet se apaga: no es un cuelgue */
VOID NucleoLog(PCSTR Que, ULONG A, ULONG B) { Log(Que, A, B); }
/* Parameters\Directa = 1: Windows tiene Wi-Fi Direct.  Si la vez anterior se corto al ponerlo (DirectaVa), este encendido va sin el */
BOOLEAN NucleoDirecto(VOID)
{
    g_PAparato = g_PPapel = SIN_PUERTO; g_ConDirecto = FALSE;
    if (g_Ensayo) { g_Variante = g_Ensayo - 1; return g_Variante != 0; }
    if (!ParamLee(L"Directa", 0) || !(g_Variante = ParamLee(L"Variante", 0))) return FALSE;
    if (ParamLee(L"DirectaVa", 0)) { Log("DIRECTO: la vez anterior se corto: este encendido, sin Wi-Fi Direct"); ParamPon(L"DirectaVa", 0); return FALSE; }
    ParamPon(L"DirectaVa", 1); g_ConDirecto = TRUE;
    return TRUE;
}
/* Los datos de una orden, en hexadecimal, para entender que pide Windows */
VOID NucleoVuelca(PCSTR Que, ULONG Id, ULONG Puerto, const UCHAR *D, ULONG N)
{
    static const CHAR h[] = "0123456789ABCDEF"; CHAR s[129]; static ULONG dichas;
    if (dichas > 400) return;
    Log("%s: %u, puerto %u, %u bytes", Que, Id, Puerto, N);
    for (ULONG o = 0; o < min(N, 1024); o += 64) { ULONG k = 0; for (; k < 64 && o + k < N; k++) { s[2 * k] = h[D[o + k] >> 4]; s[2 * k + 1] = h[D[o + k] & 15]; } s[2 * k] = 0; Log("    %s", s); dichas++; }
}
