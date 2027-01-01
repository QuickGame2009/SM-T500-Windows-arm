/*
 * T500Dsp - el ADSP del SM-T500, el procesador que lleva el sonido y los sensores.
 *
 *   fw.h     arrancarlo (TrustZone)            smem.h   memoria compartida y avisos
 *   glink.h  canales de mensajes               apr.h    ordenes de sonido
 *   flujo.h  mandar sonido                     amp.h    amplificadores
 *   rpc.h    llamadas del ADSP a nosotros      disco.h  los ficheros que nos pide
 *   sens.h   los sensores                      giro.h   el acelerometro, para Windows (luz.h, el de luz)
 *
 * Al encender la tablet arranca el ADSP (una sola vez) y deja puestos los ajustes y las protecciones de los cuatro amplificadores, apagados.
 * La tarjeta de sonido de Windows es otro driver, T500Audio, que le da el sonido (common/t500dsp.h).  Altavoces, reloj y pines se encienden cuando
 * algo suena, y se apagan a los 8 segundos de silencio.
 * Parameters\Paso: el paso en el que va el arranque; si al encender no es 0, la vez anterior se corto ahi.  Cortes: cuantas van seguidas.  Con una se vuelve
 * a intentar (lo normal es que se apagara la tablet mientras encendia); con 2, 3 o 4 se salta este encendido y se intenta en el siguiente; con 5, hasta poner Cortes a 0.
 * Parameters\Volumen: tope de los amplificadores, 255 = 0 dB (de serie, como Samsung), 0,375 dB por paso.
 * Parameters\Giro: con que lado arriba se empieza (0, el de siempre): que altavoces hacen de izquierda.  Luego sigue a la tablet, si el giro de
 * Windows no esta bloqueado.  Parameters\GiroFijo = 1: no seguirla.
 * Parameters\Sensores: 0 = sin sensores.  FallosSens, CaidasSens: con 2 cortes al arrancarlos, o 3 caidas del ADSP, no se vuelven a encender.
 * Parameters\Luz: 0 = sin el sensor de luz.
 * Parameters\Ejes: cuartos de vuelta entre la tablet de pie y la pantalla segun Windows (0 a 3), y 4 mas si va en espejo.
 * Registro: C:\Windows\T500Dsp.log
 */
#include <ntifs.h>         /* incluye ntddk.h; hace falta para mirar carpetas */
#include <wdf.h>
#include <vhf.h>
#include <ntstrsafe.h>
#define T500_LOG L"\\SystemRoot\\T500Dsp.log"
static volatile unsigned long g_LogOpc = 2;     /* FILE_WRITE_THROUGH mientras arranca el ADSP, por si se corta; luego 0: esperar al disco corta el sonido */
#define T500_LOG_OPC g_LogOpc
#include "../../common/t500log.h"
#define T500RPM_CON_RECURSOS
#define T500RPM_SIN_LDO
#include "../../common/t500rpm.h"
#include "../../common/t500scm.h"
#include "../../common/t500dsp.h"

DRIVER_INITIALIZE DriverEntry;
#define R32(b, o)     READ_REGISTER_ULONG((volatile ULONG *)((b) + (o)))
#define W32(b, o, v)  WRITE_REGISTER_ULONG((volatile ULONG *)((b) + (o)), (v))
#define Dsb()         __dsb(_ARM64_BARRIER_SY)
static PUCHAR g_Apcs;                   /* avisos a los otros procesadores: 0x0F111000 + 8 */

static KEVENT g_Fin;
static VOID ClienteFinge(VOID);         /* flujo.h */

#include "smem.h"
#include "glink.h"
#include "apr.h"
#include "fw.h"
static PUCHAR Mapa(ULONG64 Fis, ULONG Tam, ULONG Cache)
{
    PHYSICAL_ADDRESS pa; pa.QuadPart = Fis;
    return (PUCHAR)MmMapIoSpaceEx(pa, Tam, PAGE_READWRITE | Cache);
}
#include "../../common/t500smmu.h"
#include "flujo.h"
#include "amp.h"
static ULONG ParamLee(PCWSTR Nombre, ULONG Defecto);
static VOID ParamApunta(PCWSTR Nombre, ULONG V);
#include "giro.h"
#include "luz.h"
static BOOLEAN g_Luz;                   /* Parameters\Luz, y su alimentacion encendida */
#include "disco.h"
#include "rpc.h"
#include "sens.h"
#include "micro.h"

static PKTHREAD g_Hilo; static volatile BOOLEAN g_Dormir, g_Sonando; static ULONG g_Volumen, g_Veces;

static VOID Entretanto(VOID)            /* mientras se espera otra cosa: que no se corte lo que suena ni lo que se graba */
{
    static BOOLEAN dentro;
    if (dentro) return;
    dentro = TRUE;
    if (g_Suena) (VOID)FlujoAtender();
    if (g_MicVa) (VOID)MicAtender(); else Finge(&g_Gra, FALSE);         /* a lo que suena no se le finge: perderia el principio */
    dentro = FALSE;
}
static VOID Fino(BOOLEAN Si)            /* reloj de Windows a 1 ms */
{
    static BOOLEAN va;
    if (Si != va) { ExSetTimerResolution(Si ? 10000 : 0, Si); va = Si; }
}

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
static NTSTATUS ParamPon1(PCWSTR Nombre, ULONG V)
{
    WDFKEY k; UNICODE_STRING n; NTSTATUS st;
    RtlInitUnicodeString(&n, Nombre);
    st = WdfDriverOpenParametersRegistryKey(WdfGetDriver(), KEY_READ | KEY_WRITE, WDF_NO_OBJECT_ATTRIBUTES, &k);
    if (!NT_SUCCESS(st)) return st;
    st = WdfRegistryAssignULong(k, &n, V);
    if (NT_SUCCESS(st)) st = ZwFlushKey(WdfRegistryWdmGetHandle(k));
    WdfRegistryClose(k);
    return st;
}
static VOID ParamApunta(PCWSTR Nombre, ULONG V)         /* sin prisa por llegar al disco */
{
    WDFKEY k; UNICODE_STRING n;
    RtlInitUnicodeString(&n, Nombre);
    if (!NT_SUCCESS(WdfDriverOpenParametersRegistryKey(WdfGetDriver(), KEY_READ | KEY_WRITE, WDF_NO_OBJECT_ATTRIBUTES, &k))) return;
    (VOID)WdfRegistryAssignULong(k, &n, V);
    WdfRegistryClose(k);
}
/* Al encender, Windows tarda unos segundos en dejar guardar el registro: se espera */
static BOOLEAN ParamPon(PCWSTR Nombre, ULONG V)
{
    NTSTATUS st = ParamPon1(Nombre, V), antes = st; ULONG i = 0;
    for (; !NT_SUCCESS(st) && i < 180 && !KeReadStateEvent(&g_Fin); i++) { ClienteFinge(); Espera(500); st = ParamPon1(Nombre, V); }
    if (i) Log("registro: %ws no se pudo guardar al principio (%08X); a los %u ms, %08X", Nombre, antes, i * 500, st);
    return NT_SUCCESS(st);
}
static BOOLEAN Paso(ULONG N, PCSTR Que)
{
    if (KeReadStateEvent(&g_Fin)) return FALSE;
    Log("---- %u. %s", N, Que);
    return ParamPon(L"Paso", N);
}

static BOOLEAN EsperaBit(ULONG Bit, ULONG Ms)
{
    LARGE_INTEGER f, t0 = KeQueryPerformanceCounter(&f); ULONG ms, e;
    do {
        e = Smp2pEstado();
        ms = (ULONG)((KeQueryPerformanceCounter(NULL).QuadPart - t0.QuadPart) * 1000 / f.QuadPart);
        if (e & Bit) { Log("SMP2P: estado %X a los %u ms", e, ms); return TRUE; }
        if (e & B_FATAL) { Log("SMP2P: el ADSP se ha caido (%X) a los %u ms", e, ms); return FALSE; }
        Espera(1);
    } while (ms < Ms);
    Log("SMP2P: sin noticias en %u ms (estado %X)", Ms, e);
    return FALSE;
}

static BOOLEAN Rpm(ULONG Tipo)          /* T500Rpm puede tardar un poco mas que nosotros en estar listo */
{
    NTSTATUS st = STATUS_DEVICE_NOT_READY;
    for (ULONG i = 0; i < 150 && !KeReadStateEvent(&g_Fin); i++) { st = RpmRecurso(Tipo, 0, VLVL, 384); if (st != STATUS_DEVICE_NOT_READY) break; ClienteFinge(); Espera(200); }
    if (!NT_SUCCESS(st)) Log("RPM: %08X: %08X", Tipo, st);
    return NT_SUCCESS(st);
}

/* ---- encender y apagar el sonido ---- */
static VOID SonidoCerrar(VOID)
{
    g_Va = FALSE;
    AmpPararTodos();
    if (g_Ca[C_APR].Abierto && !(Smp2pEstado() & B_FATAL)) {
        FlujoCerrar();
        if (g_Puerto) AfePuerto(FALSE);
        if (g_Reloj) AfeReloj(0);
        PinesCerrar();
        VotoFuera(VOTA_SONIDO);
    }
    g_Suena = FALSE; g_Sonando = FALSE;
}
static BOOLEAN SonidoAbrir(VOID)        /* todo menos los amplificadores: de momento va silencio */
{
    g_Sonando = TRUE;
    return Voto(VOTA_SONIDO) && PinesAbrir() && FlujoAbrir() && AfeReloj(1536000) && AfePuerto(TRUE) && FlujoEmpezar() && FlujoEspera(40);
}
static ULONG AltavocesSi(VOID)
{
    ULONG n = 0;
    for (ULONG i = 0; i < 4; i++) if (g_Amp[i].Listo && !g_Amp[i].Mal) {
        if (AmpSonar(&g_Amp[i], (UCHAR)g_Volumen)) n++;
        else { Log("AMP %02X: no se enciende", g_Amp[i].Dir); if (++g_Amp[i].Fallos >= 3) g_Amp[i].Mal = TRUE; }
    }
    return n;
}

static BOOLEAN Preparar(VOID)
{
    ULONG n = 0; BOOLEAN ok;
    if (!Paso(1, "memoria compartida")) return FALSE;
    g_Apcs = Mapa(0x0F111000ull, 0x1000, PAGE_NOCACHE);
    g_Smem = Mapa(SMEM_FIS, SMEM_TAM, PAGE_WRITECOMBINE);
    g_Mutex = Mapa(MUTEX_FIS, 0x1000, PAGE_NOCACHE);
    if (!g_Apcs || !g_Smem || !g_Mutex || !SmemAbrir() || !Smp2pPreparar()) return FALSE;
    if (!Paso(2, "alimentacion") || !Rpm(LPI_CX) || !Rpm(LPI_MX)) return FALSE;
    if (g_Quiero != (1u << C_APR) && ParamLee(L"Luz", 1)) {      /* antes que el ADSP, que lo busca al empezar */
        T500RPM_LDO l = { 21, 1, 2400000, 0 }; const NTSTATUS st = RpmEnviar(IOCTL_T500RPM_LDO, &l, sizeof(l));
        g_Luz = NT_SUCCESS(st); Log("luz: alimentacion del sensor (L21, 2,4 V): %08X", st);
        if (g_Luz) Espera(20);
    }
    if (!Paso(3, "arrancar el ADSP") || !FwEstreno() || !FwArrancar()) return FALSE;
    if (!Paso(4, "avisos") || !EsperaBit(B_LISTO, 10000)) return FALSE;
    if (!Paso(5, "canales") || !GlinkPreparar() || !TxOrden(G_VER, 1, g_Fun)) return FALSE;
    if (!Hasta(&g_Ca[C_APR].Abierto, 15000)) { Log("GLINK: no se abre el canal de sonido (version %u, ofrecido %u)", g_Can.Version, g_Ca[C_APR].Suyo); return FALSE; }
    if (!Paso(6, "servicios de sonido") || !AprPresentarse()) return FALSE;
    if (!Paso(7, "sonido en silencio")) return FALSE;
    { const HANDLE t = SmmuTurno(); const BOOLEAN va = SmmuAbrir(); SmmuFin(t); if (!va) return FALSE; }
    ok = SonidoAbrir() && FlujoComprobar(300);
    if (!ok) Log("el sonido no va a su ritmo: los altavoces no se encienden");
    if (ok && Paso(8, "ajustes de los amplificadores") && AmpAbrir() && FsmAbrir()) for (ULONG i = 0; i < 4; i++) if (AmpPreparar(&g_Amp[i])) n++;
    SonidoCerrar();
    Log("altavoces listos: %u de 4", n);
    return n != 0;
}

static BOOLEAN GiroLibre(VOID)          /* gira Windows la pantalla solo?  Bloqueado, los altavoces se quedan como esten */
{
    RTL_QUERY_REGISTRY_TABLE t[2] = { 0 }; ULONG v = 1;
    t[0].Flags = RTL_QUERY_REGISTRY_DIRECT | RTL_QUERY_REGISTRY_TYPECHECK; t[0].Name = L"Enable"; t[0].EntryContext = &v; t[0].DefaultType = (REG_DWORD << RTL_QUERY_REGISTRY_TYPECHECK_SHIFT) | REG_NONE;
    (VOID)RtlQueryRegistryValues(RTL_REGISTRY_ABSOLUTE, L"\\Registry\\Machine\\SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\AutoRotation", t, NULL, NULL);
    return v != 0;
}

static VOID Hilo(PVOID C)
{
    GROUP_AFFINITY una = { 0 }, antes; LARGE_INTEGER d; ULONG estado = 0, fallos = 0, malMic = 0, malesMic = 0, sensF = 0; BOOLEAN graba = FALSE, listo, caido, prisa = FALSE, sensOk = FALSE; LONGLONG ultimo = 0, ultMic = 0, micT = 0, sensT = 0, giroT = 0; const BOOLEAN giraN = !ParamLee(L"GiroFijo", 0), pruebas = ParamLee(L"Pruebas", 0) != 0; LONGLONG pruT = 0, vigT = 0; PVOID que[2] = { &g_Fin, &g_Algo };
    UNREFERENCED_PARAMETER(C);
    una.Mask = 1;                       /* TrustZone, siempre desde el nucleo 0 */
    KeSetSystemGroupAffinityThread(&una, &antes);
    ParamPon(L"Hecho", 0);
    if (ParamLee(L"Sensores", 1) && ParamLee(L"CaidasSens", 0) < 3) {
        sensF = ParamLee(L"FallosSens", 0);
        if (sensF >= 2) Log("sensores: %u cortes seguidos al arrancarlos: se dejan apagados", sensF); else g_Quiero = (1u << CANALES) - 1;
    }
    listo = Preparar();
    KeRevertToUserGroupAffinityThread(&antes);
    ParamPon(L"Paso", 0);
    if (ParamLee(L"Cortes", 0)) ParamPon(L"Cortes", 0);
    ParamPon(L"Hecho", listo ? 1 : 2);
    Log("==== %s", listo ? "LISTO" : "sin sonido");
    g_LogOpc = 0;
    caido = g_Smem && (Smp2pEstado() & B_FATAL) != 0;
    if (caido) PorQueCayo();
    if (listo && !caido && g_Quiero != (1u << C_APR) && ParamPon(L"FallosSens", sensF + 1)) {
        Log("---- sensores");
        SensEmpezar();
        sensT = Ahora();
        if (!g_Sens) { ParamPon(L"FallosSens", 0); sensOk = TRUE; Log("sensores: sin sensores"); }
    } else sensOk = TRUE;
    KeSetPriorityThread(KeGetCurrentThread(), 26);
    for (;;) {
        NTSTATUS st; BOOLEAN corre;
        d.QuadPart = -10000ll * (prisa ? 1 : g_Sonando || g_MicSi ? 2 : g_Cli.Corre || g_Gra.Corre ? 10 : 50);
        st = KeWaitForMultipleObjects(2, que, WaitAny, Executive, KernelMode, FALSE, &d, NULL);
        if (st == STATUS_WAIT_0) break;
        if (g_EnMarcha && g_Smem) {
            ULONG e = Smp2pEstado();
            if (e != estado) { Log("SMP2P: estado %X", e); if ((e & B_FATAL) && !caido) { caido = TRUE; g_Va = FALSE; PorQueCayo(); if (g_Sens) { g_Sens = FALSE; ParamPon(L"CaidasSens", ParamLee(L"CaidasSens", 0) + 1); } } estado = e; }
        }
        /* diez segundos sin cortes.  Era un minuto, y dos encendidos cortos seguidos dejaban sin giro ni brillo: al apagar, Windows no avisa (30-dic) */
        if (!sensOk && Ahora() - sensT > 10 * g_Frec) { sensOk = g_SensQuieto = TRUE; ParamPon(L"FallosSens", 0); Log("sensores: arranque dado por bueno"); }
        prisa = listo && !caido && !g_Can.Roto && SensAtender();
        if (g_Sens && Ahora() - vigT > g_Frec) {
            vigT = Ahora();
            if (Vigila(&g_GiV, g_VhfVa, "giro")) { GiQuitar(); GiCrear(g_Disp); }
            if (Vigila(&g_LuV, g_LuVa, "luz")) { LuQuitar(); LuCrear(g_Disp); }
        }
        if (g_Arriba != g_Giro && Ahora() - giroT > g_Frec) {
            giroT = Ahora();
            if (giraN && GiroLibre()) { BOOLEAN ok = TRUE; static ULONG dichos; g_Giro = g_Arriba; if (g_Va && listo && !caido) ok = AmpGira(); if (dichos++ < 12 || !ok) Log("altavoces: arriba, el lado %u%s", g_Giro, ok ? "" : "  MAL"); }
        }
        corre = g_Cli.Corre;
        if (pruebas && sensOk && listo && !caido && !g_Can.Roto && !g_Dormir && Ahora() - pruT > g_Frec) {
            pruT = Ahora();
            if (ParamLee(L"Micro", 0) && ParamPon(L"Micro", 0) && ParamPon(L"MicroHecho", 0)) {
                const BOOLEAN c = g_Callado;
                if (g_MicSi) MicCerrar();
                if (g_Sonando) SonidoCerrar();          /* lo que suene sigue despues */
                g_Callado = FALSE; g_LogOpc = 2; ParamPon(L"MicroHecho", MicPrueba()); g_LogOpc = 0; g_Callado = c;
                continue;
            }
        }
        if (!listo || caido || g_Can.Roto) { if (g_Va || g_Sonando) SonidoCerrar(); if (g_MicSi) MicCerrar(); ClienteFinge(); Fino(FALSE); continue; }
        if (g_Sonando) {
            if (!FlujoAtender()) { Log("el sonido se ha cortado"); SonidoCerrar(); fallos++; continue; }
            if (corre) ultimo = Ahora();
            if (g_Dormir || Ahora() - ultimo > 8 * g_Frec) {
                if (g_Huecos) Log("cortes de sonido: %u (el ultimo, a los %u ms de empezar)", g_Huecos, g_HuecoMs);
                SonidoCerrar();
            }
        } else {
            if (g_Can.Version) RxTodo();
            if (corre && !g_Dormir && fallos < 3) {
                const LONGLONG t0 = Ahora();
                Fino(TRUE);
                g_Callado = g_Veces >= 2;
                if (!g_Callado) Log("---- suena algo (%u)", g_Veces + 1);
                if (SonidoAbrir() && AltavocesSi()) {
                    if (!g_Callado) { Log("altavoces encendidos en %u ms", (ULONG)((Ahora() - t0) * 1000 / g_Frec)); for (ULONG i = 0; i < 4; i++) if (g_Amp[i].On) AmpMirar1(g_Amp[i].Dir, "sonando"); }
                    ultimo = Ahora(); g_Va = TRUE; g_Veces++; fallos = 0;
                } else { SonidoCerrar(); if (++fallos >= 3) Log("tres veces sin poder sonar: no se intenta mas hasta reiniciar"); }
            } else ClienteFinge();
        }
        /* el microfono, solo mientras alguien graba */
        corre = g_Gra.Corre;
        if (corre && !graba) malMic = 0;        /* otro que graba: se vuelve a intentar */
        graba = corre;
        if (g_MicSi) {
            if (!MicAtender()) { Log("el microfono se ha cortado"); MicCerrar(); malMic++; malesMic++; micT = Ahora(); continue; }
            if (malMic && Ahora() - g_MicT0 > 10 * g_Frec) malMic = 0;
            if (corre) ultMic = Ahora();
            if (g_Dormir || Ahora() - ultMic > 2 * g_Frec) MicCerrar();
        } else if (corre && !g_Dormir && malMic < 6 && malesMic < 30 && (!malMic || Ahora() - micT > g_Frec / 5)) {
            const LONGLONG t0 = Ahora();
            Fino(TRUE);
            g_Callado = g_MicVeces >= 4 && !malesMic;
            MLog("---- alguien graba (%u)", g_MicVeces + 1);
            if (MicAbrir() == 1) { g_MicVa = TRUE; ultMic = Ahora(); g_MicVeces++; MLog("microfono encendido en %u ms", (ULONG)((Ahora() - t0) * 1000 / g_Frec)); }
            else { micT = Ahora(); malesMic++; if (++malMic >= 6) Log("seis veces sin poder grabar: se vuelve a intentar cuando otro programa grabe"); }
        } else Finge(&g_Gra, FALSE);
        Fino(g_Sonando || g_MicSi);
    }
    if (g_MicSi) MicCerrar();
    if (g_Sonando) SonidoCerrar();
    Fino(FALSE);
    if (!sensOk) ParamPon(L"FallosSens", 0);              /* se para por las buenas */
    /* el ADSP se queda en marcha, y la memoria del sonido con el */
    PsTerminateSystemThread(STATUS_SUCCESS);
}

/* Sin el ADSP: que el reloj del sonido siga andando.  Parado, los videos y los juegos se quedan esperandolo */
static VOID HiloMudo(PVOID C)
{
    LARGE_INTEGER d;
    UNREFERENCED_PARAMETER(C);
    do { ClienteFinge(); d.QuadPart = -10000ll * (g_Cli.Corre || g_Gra.Corre ? 10 : 50); } while (KeWaitForSingleObject(&g_Fin, Executive, KernelMode, FALSE, &d) == STATUS_TIMEOUT);
    PsTerminateSystemThread(STATUS_SUCCESS);
}

static const T500DSP_SONIDO g_Sonido = { T500DSP_VERSION, { CliAbrir, CliCerrar, CliMarcha, CliAlPrincipio, CliPosicion }, { GraAbrir, GraCerrar, GraMarcha, GraAlPrincipio, GraPosicion } };
static VOID EvtInterna(WDFQUEUE Q, WDFREQUEST R, size_t Sale, size_t Entra, ULONG Orden)
{
    T500DSP_SONIDO *s; NTSTATUS st = STATUS_INVALID_DEVICE_REQUEST;
    UNREFERENCED_PARAMETER(Q); UNREFERENCED_PARAMETER(Sale); UNREFERENCED_PARAMETER(Entra);
    if (Orden == IOCTL_T500DSP_SONIDO) { st = WdfRequestRetrieveOutputBuffer(R, sizeof(*s), (PVOID *)&s, NULL); if (NT_SUCCESS(st)) *s = g_Sonido; }
    WdfRequestCompleteWithInformation(R, st, NT_SUCCESS(st) ? sizeof(*s) : 0);
}

static NTSTATUS EvtPrepare(WDFDEVICE D, WDFCMRESLIST A, WDFCMRESLIST B)
{
    HANDLE h; OBJECT_ATTRIBUTES oa; ULONG p, c; static BOOLEAN saltado;      /* el intento, uno por encendido: Windows puede pedir esto varias veces */
    UNREFERENCED_PARAMETER(D); UNREFERENCED_PARAMETER(A); UNREFERENCED_PARAMETER(B);
    if (g_Hilo) return STATUS_SUCCESS;
    Log("======== T500Dsp");
    p = ParamLee(L"Paso", 0);
    c = ParamLee(L"Cortes", 0);
    if (p) {
        c = min(c + 1, 5); ParamApunta(L"Cortes", c); ParamApunta(L"Paso", 0);
        Log("la vez anterior se corto en el paso %u (van %u seguidas): %s", p, c, c == 1 ? "se intenta otra vez" : c < 5 ? "este encendido, sin el ADSP; el siguiente se intenta" : "no se arranca mas (poner Parameters\\Cortes a 0)");
    }
    if (c >= 5 || (p && c > 1)) saltado = TRUE;
    if (saltado) Log("este encendido va sin sonido, giro ni brillo automatico");
    g_Volumen = min(ParamLee(L"Volumen", 0xFF), 0xFF);
    g_Giro = g_Arriba = ParamLee(L"Giro", 0) & 3;
    KeClearEvent(&g_Fin);
    InitializeObjectAttributes(&oa, NULL, OBJ_KERNEL_HANDLE, NULL, NULL);
    if (NT_SUCCESS(PsCreateSystemThread(&h, THREAD_ALL_ACCESS, &oa, NULL, NULL, saltado ? HiloMudo : Hilo, NULL))) {
        if (!NT_SUCCESS(ObReferenceObjectByHandle(h, THREAD_ALL_ACCESS, *PsThreadType, KernelMode, (PVOID *)&g_Hilo, NULL))) g_Hilo = NULL;
        ZwClose(h);
    }
    return STATUS_SUCCESS;
}
static NTSTATUS EvtRelease(WDFDEVICE D, WDFCMRESLIST A)
{
    UNREFERENCED_PARAMETER(D); UNREFERENCED_PARAMETER(A);
    if (g_Hilo) {
        KeSetEvent(&g_Fin, 0, FALSE);
        KeWaitForSingleObject(g_Hilo, Executive, KernelMode, FALSE, NULL);
        ObDereferenceObject(g_Hilo);
        g_Hilo = NULL;
    }
    GiQuitar(); LuQuitar();
    return STATUS_SUCCESS;
}
static NTSTATUS EvtD0Entry(WDFDEVICE D, WDF_POWER_DEVICE_STATE S) { UNREFERENCED_PARAMETER(D); UNREFERENCED_PARAMETER(S); g_Dormir = FALSE; return STATUS_SUCCESS; }
static NTSTATUS EvtD0Exit(WDFDEVICE D, WDF_POWER_DEVICE_STATE S)        /* al apagar o dormir: altavoces y microfono fuera antes de que se vaya la corriente */
{
    UNREFERENCED_PARAMETER(D); UNREFERENCED_PARAMETER(S);
    g_Dormir = TRUE;
    KeSetEvent(&g_Algo, 0, FALSE);
    for (ULONG i = 0; i < 300 && g_Hilo && (g_Sonando || g_MicSi); i++) Espera(10);
    return STATUS_SUCCESS;
}

static NTSTATUS EvtDeviceAdd(WDFDRIVER Driver, PWDFDEVICE_INIT Init)
{
    DECLARE_CONST_UNICODE_STRING(nombre, T500DSP_NOMBRE);
    DECLARE_CONST_UNICODE_STRING(sddl, L"D:P(A;;GA;;;SY)");
    WDF_PNPPOWER_EVENT_CALLBACKS pp; WDF_IO_QUEUE_CONFIG qc; WDFDEVICE dev; NTSTATUS st;
    UNREFERENCED_PARAMETER(Driver);
    WDF_PNPPOWER_EVENT_CALLBACKS_INIT(&pp);
    pp.EvtDevicePrepareHardware = EvtPrepare;
    pp.EvtDeviceReleaseHardware = EvtRelease;
    pp.EvtDeviceD0Entry = EvtD0Entry;
    pp.EvtDeviceD0Exit = EvtD0Exit;
    WdfDeviceInitSetPnpPowerEventCallbacks(Init, &pp);
    st = WdfDeviceInitAssignName(Init, &nombre);
    if (NT_SUCCESS(st)) st = WdfDeviceInitAssignSDDLString(Init, &sddl);
    if (!NT_SUCCESS(st)) return st;
    st = WdfDeviceCreate(&Init, WDF_NO_OBJECT_ATTRIBUTES, &dev);
    if (!NT_SUCCESS(st)) return st;
    g_Disp = dev; KeInitializeSpinLock(&g_GiLlave); GiCrear(dev); LuCrear(dev);
    WDF_IO_QUEUE_CONFIG_INIT_DEFAULT_QUEUE(&qc, WdfIoQueueDispatchParallel);
    qc.PowerManaged = WdfFalse;
    qc.EvtIoInternalDeviceControl = EvtInterna;
    return WdfIoQueueCreate(dev, &qc, WDF_NO_OBJECT_ATTRIBUTES, WDF_NO_HANDLE);
}

NTSTATUS DriverEntry(PDRIVER_OBJECT DriverObject, PUNICODE_STRING RegistryPath)
{
    WDF_DRIVER_CONFIG cfg; LARGE_INTEGER f;
    KeInitializeEvent(&g_Fin, NotificationEvent, FALSE);
    KeInitializeEvent(&g_Algo, SynchronizationEvent, FALSE);
    KeInitializeSpinLock(&g_CliCerrojo);
    KeQueryPerformanceCounter(&f); g_Frec = f.QuadPart;
    WDF_DRIVER_CONFIG_INIT(&cfg, EvtDeviceAdd);
    return WdfDriverCreate(DriverObject, RegistryPath, WDF_NO_OBJECT_ATTRIBUTES, &cfg, WDF_NO_HANDLE);
}
