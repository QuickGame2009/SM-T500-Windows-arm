/*
 * T500Caja: caja negra.  Si Windows cae (pantallazo azul) y no consigue guardar el volcado, deja el codigo, la pila y los
 * drivers cargados en la RAM que la tablet reserva para los registros de caidas (ss_plog / ramoops), que aguanta un reinicio.
 * Al encender pasa lo que encuentre a C:\Windows\T500Caja.log.  Servicio de nucleo suelto (sin .inf): no toca ningun aparato.
 */
#include <ntddk.h>
#include <ntstrsafe.h>
#define T500_LOG L"\\SystemRoot\\T500Caja.log"
#include "../../common/t500log.h"

#define CAJA_A      0x71200000ull       /* dos copias, en trozos distintos de la zona reservada (71100000 a 71400000) */
#define CAJA_B      0x71380000ull
#define MARCA       0x616A614330303554ull       /* "T500Caja" */
#define VERSION     1
#define MODULOS     384
#define PILA1       0x6000
#define PILA2       0x4000
#define SALIDAS     32

typedef struct { ULONG64 Base; ULONG Tam; CHAR Nombre[20]; } MODULO;
typedef struct { ULONG64 T; ULONG Pid; CHAR Nombre[16]; ULONG Hueco; } SALIDA;
typedef struct {
    ULONG64 Marca, NoMarca; ULONG Version, Tam;
    ULONG64 Latido, Hora;               /* ultimo latido: tiempo encendida y hora (100 ns) */
    ULONG Apagar;                       /* 1 = Windows avisa de que se apaga, 2 = discos ya cerrados */
    ULONG Cae;                          /* 1 = ha habido pantallazo, 2 = ademas acabaron los avisos */
    ULONG Codigo, Origen;               /* quien dijo el codigo: 1 AddPages, 2 Triage, 4 cabecera */
    ULONG64 P[4], Sp, Tope, TCae, Hilo;
    CHAR Proceso[16];
    ULONG NMod, NPila1, NPila2, NSal;
    SALIDA Sal[SALIDAS];
    MODULO Mod[MODULOS];
    UCHAR Pila1[PILA1], Pila2[PILA2];
} CAJA;

typedef struct { HANDLE S; PVOID M, Base; ULONG Tam, F; USHORT O, I, L, Nom; UCHAR Ruta[256]; } SMOD;
typedef struct { ULONG N; ULONG Hueco; SMOD M[1]; } SMODS;
NTSYSAPI NTSTATUS NTAPI ZwQuerySystemInformation(ULONG Clase, PVOID B, ULONG N, PULONG Hecho);
NTKERNELAPI PCHAR PsGetProcessImageFileName(PEPROCESS P);
NTKERNELAPI NTSTATUS PsLookupProcessByProcessId(HANDLE Id, PEPROCESS *P);

static CAJA *g_C[2], *g_M;              /* las dos copias en la RAM reservada, y la lista de drivers en memoria normal */
static CAJA *g_Vieja; static ULONG g_Hay;
static KBUGCHECK_CALLBACK_RECORD g_R1; static KBUGCHECK_REASON_CALLBACK_RECORD g_R2, g_R3;
static KTIMER g_Reloj; static KDPC g_Dpc; static LONG g_Ya; static LONG g_NSal;
static DECLSPEC_ALIGN(16) UCHAR g_Cab[0x2000];

#define TODAS(c) for (ULONG i_ = 0; i_ < 2; i_++) for (CAJA *c = g_C[i_]; c; c = NULL)
static VOID Fijar(VOID) { __dsb(_ARM64_BARRIER_SY); }

static VOID Guardar(VOID)               /* lo primero: la pila tal cual, sin llamar a casi nada */
{
    ULONG64 sp = (ULONG64)&sp & ~15ull, tope = 0;
    if (InterlockedExchange(&g_Ya, 1)) return;
    TODAS(c) { c->Cae = 1; c->Sp = sp; c->TCae = KeQueryInterruptTime(); } Fijar();
    for (ULONG n = 0; n < PILA1; ) {
        const ULONG64 d = sp + n; const ULONG k = min(PILA1 - n, (ULONG)(0x1000 - (d & 0xFFF)));
        if (!MmIsAddressValid((PVOID)d)) break;
        TODAS(c) { RtlCopyMemory(c->Pila1 + n, (PVOID)d, k); c->NPila1 = n + k; } Fijar();
        n += k;
    }
    tope = (ULONG64)IoGetInitialStack();
    TODAS(c) { c->Tope = tope; c->Hilo = (ULONG64)KeGetCurrentThread(); } Fijar();
    if (tope && (tope <= sp || tope > sp + PILA1)) for (ULONG n = 0; n < PILA2; n += 0x1000) {     /* la del hilo, si es otra */
        const ULONG64 d = (tope & ~0xFFFull) - PILA2 + n;
        if (!MmIsAddressValid((PVOID)d)) continue;
        TODAS(c) { RtlCopyMemory(c->Pila2 + n, (PVOID)d, 0x1000); c->NPila2 = PILA2; } Fijar();
    }
    TODAS(c) RtlCopyMemory(c->Proceso, PsGetProcessImageFileName(PsGetCurrentProcess()), 15); Fijar();
}
static VOID Codigo(ULONG Quien, ULONG C, const ULONG64 *P)
{
    TODAS(c) { if (C) c->Codigo = C; if (P) RtlCopyMemory(c->P, P, 32); c->Origen |= Quien; } Fijar();
}
static VOID AlCaer(PVOID B, ULONG N)
{
    UNREFERENCED_PARAMETER(B); UNREFERENCED_PARAMETER(N);
    Guardar();
    KeInitializeCrashDumpHeader(1 /* volcado entero */, 0, g_Cab, sizeof(g_Cab), NULL);
    { const ULONG c = *(ULONG *)(g_Cab + 0x38); if (c && c != 0x45474150) Codigo(4, c, (ULONG64 *)(g_Cab + 0x40)); }
    TODAS(c) c->Cae = 2; Fijar();
}
static VOID AlCaer2(KBUGCHECK_CALLBACK_REASON R, PKBUGCHECK_REASON_CALLBACK_RECORD Rec, PVOID D, ULONG N)
{
    UNREFERENCED_PARAMETER(Rec);
    Guardar();
    if (R == KbCallbackAddPages && N >= sizeof(KBUGCHECK_ADD_PAGES)) Codigo(1, ((KBUGCHECK_ADD_PAGES *)D)->BugCheckCode, NULL);
    else if (R == KbCallbackTriageDumpData && N >= sizeof(KBUGCHECK_TRIAGE_DUMP_DATA)) {
        const KBUGCHECK_TRIAGE_DUMP_DATA *t = (KBUGCHECK_TRIAGE_DUMP_DATA *)D; const ULONG64 p[4] = { t->BugCheckParameter1, t->BugCheckParameter2, t->BugCheckParameter3, t->BugCheckParameter4 };
        Codigo(2, t->BugCheckCode, p);
    }
}

static KDEFERRED_ROUTINE Latido;
static VOID Latido(PKDPC D, PVOID A, PVOID B, PVOID X)
{
    LARGE_INTEGER h; const ULONG64 t = KeQueryInterruptTime();
    UNREFERENCED_PARAMETER(D); UNREFERENCED_PARAMETER(A); UNREFERENCED_PARAMETER(B); UNREFERENCED_PARAMETER(X);
    KeQuerySystemTime(&h);
    TODAS(c) { c->Latido = t; c->Hora = h.QuadPart; }
    Fijar();
}
static VOID Proceso(HANDLE Padre, HANDLE Id, BOOLEAN Nace)      /* los ultimos programas en cerrarse: por donde iba al apagar */
{
    SALIDA s = { 0 }; PEPROCESS p; ULONG n;
    UNREFERENCED_PARAMETER(Padre);
    if (Nace || !NT_SUCCESS(PsLookupProcessByProcessId(Id, &p))) return;
    s.T = KeQueryInterruptTime(); s.Pid = HandleToULong(Id); RtlCopyMemory(s.Nombre, PsGetProcessImageFileName(p), 15);
    ObDereferenceObject(p);
    n = (ULONG)InterlockedIncrement(&g_NSal);
    TODAS(c) { c->Sal[(n - 1) % SALIDAS] = s; c->NSal = n; }
    Fijar();
}
static VOID UnModulo(ULONG64 Base, ULONG Tam, const CHAR *Nom)
{
    const LONG i = InterlockedIncrement((volatile LONG *)&g_M->NMod) - 1; MODULO m = { 0 };
    if (i >= MODULOS) return;
    m.Base = Base; m.Tam = Tam; RtlStringCbCopyA(m.Nombre, sizeof(m.Nombre), Nom);
    TODAS(c) { c->Mod[i] = m; c->NMod = i + 1; }
    Fijar();
}
static VOID Imagen(PUNICODE_STRING Ruta, HANDLE Pid, PIMAGE_INFO I)
{
    CHAR n[20] = { 0 }; ULONG k = 0, j;
    if (Pid || !Ruta || !I->SystemModeImage) return;
    for (j = Ruta->Length / 2; j && Ruta->Buffer[j - 1] != L'\\'; j--) ;
    for (; j < Ruta->Length / 2u && k < 19; j++) n[k++] = (CHAR)Ruta->Buffer[j];
    UnModulo((ULONG64)I->ImageBase, (ULONG)I->ImageSize, n);
}
static VOID Modulos(VOID)
{
    ULONG n = 0; SMODS *s;
    (VOID)ZwQuerySystemInformation(11, &n, 0, &n); n += 0x4000;
    s = ExAllocatePoolWithTag(PagedPool, n, 'jaC5'); if (!s) return;
    if (NT_SUCCESS(ZwQuerySystemInformation(11, s, n, &n))) for (ULONG i = 0; i < s->N; i++) UnModulo((ULONG64)s->M[i].Base, s->M[i].Tam, (CHAR *)s->M[i].Ruta + min(s->M[i].Nom, 255));
    ExFreePoolWithTag(s, 'jaC5');
}

static DRIVER_DISPATCH Apagado;
static NTSTATUS Apagado(PDEVICE_OBJECT D, PIRP I)
{
    const UCHAR q = IoGetCurrentIrpStackLocation(I)->MajorFunction;
    UNREFERENCED_PARAMETER(D);
    if (q == IRP_MJ_SHUTDOWN) TODAS(c) c->Apagar++;
    Fijar();
    I->IoStatus.Status = q == IRP_MJ_SHUTDOWN ? STATUS_SUCCESS : STATUS_NOT_SUPPORTED; I->IoStatus.Information = 0;
    IoCompleteRequest(I, IO_NO_INCREMENT);
    return q == IRP_MJ_SHUTDOWN ? STATUS_SUCCESS : STATUS_NOT_SUPPORTED;
}

/* ---------------- lo que habia al encender ---------------- */
static BOOLEAN Buena(const CAJA *C) { return C->Marca == MARCA && C->NoMarca == ~MARCA && C->Version == VERSION && C->Tam == sizeof(CAJA); }
static VOID ContarPila(const CAJA *C, const UCHAR *P, ULONG N, PCSTR Que)
{
    ULONG d = 0;
    if (!N) return;
    Log("pila %s, %u bytes:", Que, N);
    for (ULONG o = 0; o + 8 <= N && d < 90; o += 8) {
        const ULONG64 v = *(const ULONG64 *)(P + o);
        if (v < 0xFFFF800000000000ull) continue;
        for (ULONG i = 0; i < min(C->NMod, MODULOS); i++) if (v >= C->Mod[i].Base && v - C->Mod[i].Base < C->Mod[i].Tam) { Log("  +%04X %.19s+%llX", o, C->Mod[i].Nombre, v - C->Mod[i].Base); d++; break; }
    }
}
static VOID Contar(VOID)
{
    const CAJA *c = g_Vieja; LARGE_INTEGER t; TIME_FIELDS f; ULONG n;
    if (!g_Hay) { Log("la RAM no trae nada de la vez anterior (primera vez, o estuvo apagada del todo)"); return; }
    t.QuadPart = c->Hora; ExSystemTimeToLocalTime(&t, &t); RtlTimeToTimeFields(&t, &f);
    Log("la RAM conserva lo de la vez anterior (copias buenas: %u)", g_Hay);
    Log("ultima senal de vida: %02u:%02u:%02u,%03u, a los %llu ms de encender", f.Hour, f.Minute, f.Second, f.Milliseconds, c->Latido / 10000);
    Log("%s", c->Cae ? "**** PANTALLAZO AZUL" : c->Apagar >= 2 ? "se apago bien" : c->Apagar ? "**** se quedo a medias al apagarse, sin pantallazo" : "**** se corto sin avisar");
    if (!c->Cae && c->Apagar >= 2) return;
    if (c->Cae) {
        Log("codigo %08X (%llX, %llX, %llX, %llX), origen %u, fase %u, apagando %u", c->Codigo, c->P[0], c->P[1], c->P[2], c->P[3], c->Origen, c->Cae, c->Apagar);
        Log("a los %llu ms, en %.15s, hilo %llX, pila %llX, tope %llX", c->TCae / 10000, c->Proceso, c->Hilo, c->Sp, c->Tope);
    }
    n = min(c->NSal, SALIDAS);
    for (ULONG i = 0; i < n; i++) { const SALIDA *s = &c->Sal[(c->NSal - n + i) % SALIDAS]; Log("  cerrado %.15s (%u), %lld ms antes del final", s->Nombre, s->Pid, ((LONG64)c->Latido - (LONG64)s->T) / 10000); }
    if (c->Cae) { ContarPila(c, c->Pila1, min(c->NPila1, PILA1), "del fallo"); ContarPila(c, c->Pila2, min(c->NPila2, PILA2), "del hilo"); }
}
static KSTART_ROUTINE Hilo;
static VOID Hilo(PVOID X)
{
    UNICODE_STRING us = RTL_CONSTANT_STRING(T500_LOG); OBJECT_ATTRIBUTES oa; IO_STATUS_BLOCK io; HANDLE h; NTSTATUS st = STATUS_UNSUCCESSFUL;
    UNREFERENCED_PARAMETER(X);
    InitializeObjectAttributes(&oa, &us, OBJ_KERNEL_HANDLE | OBJ_CASE_INSENSITIVE, NULL, NULL);
    for (ULONG i = 0; i < 120 && !NT_SUCCESS(st); i++) {         /* al encender, el disco tarda en dejar escribir */
        Espera(1000);
        st = ZwCreateFile(&h, FILE_APPEND_DATA | SYNCHRONIZE, &oa, &io, NULL, FILE_ATTRIBUTE_NORMAL, FILE_SHARE_READ, FILE_OPEN_IF, FILE_SYNCHRONOUS_IO_NONALERT, NULL, 0);
        if (NT_SUCCESS(st)) ZwClose(h);
    }
    Log("======== T500Caja, a los %llu s de encender; %u drivers en la lista, copias %u%u", KeQueryInterruptTime() / 10000000, g_M->NMod, g_C[0] != NULL, g_C[1] != NULL);
    Contar();
    Log("==== vigilando");
    if (g_Vieja) { ExFreePoolWithTag(g_Vieja, 'jaC5'); g_Vieja = NULL; }
    PsTerminateSystemThread(STATUS_SUCCESS);
}

NTSTATUS DriverEntry(PDRIVER_OBJECT Drv, PUNICODE_STRING Reg)
{
    static const ULONG64 donde[2] = { CAJA_A, CAJA_B };
    PDEVICE_OBJECT d1, d2; NTSTATUS st; HANDLE h; LARGE_INTEGER t; OBJECT_ATTRIBUTES oa;
    UNREFERENCED_PARAMETER(Reg);
    Drv->MajorFunction[IRP_MJ_SHUTDOWN] = Apagado;
    g_M = ExAllocatePoolWithTag(NonPagedPoolNx, sizeof(CAJA), 'jaC5'); g_Vieja = ExAllocatePoolWithTag(NonPagedPoolNx, sizeof(CAJA), 'jaC5');
    if (!g_M || !g_Vieja) goto mal;
    RtlZeroMemory(g_M, sizeof(CAJA)); g_M->Marca = MARCA; g_M->NoMarca = ~MARCA; g_M->Version = VERSION; g_M->Tam = sizeof(CAJA);
    for (ULONG i = 0; i < 2; i++) {
        PHYSICAL_ADDRESS p; CAJA *c; p.QuadPart = donde[i];
        c = MmMapIoSpaceEx(p, sizeof(CAJA), PAGE_READWRITE | PAGE_WRITECOMBINE);
        if (!c) continue;
        if (Buena(c)) { if (!g_Hay++) RtlCopyMemory(g_Vieja, c, sizeof(CAJA)); }
        RtlCopyMemory(c, g_M, sizeof(CAJA)); Fijar();
        g_C[i] = c;
    }
    if (!g_C[0] && !g_C[1]) goto mal;
    st = IoCreateDevice(Drv, 0, NULL, FILE_DEVICE_UNKNOWN, 0, FALSE, &d1);
    if (NT_SUCCESS(st)) { d1->Flags &= ~DO_DEVICE_INITIALIZING; (VOID)IoRegisterShutdownNotification(d1); }
    st = IoCreateDevice(Drv, 0, NULL, FILE_DEVICE_UNKNOWN, 0, FALSE, &d2);
    if (NT_SUCCESS(st)) { d2->Flags &= ~DO_DEVICE_INITIALIZING; (VOID)IoRegisterLastChanceShutdownNotification(d2); }
    Modulos();
    (VOID)PsSetLoadImageNotifyRoutine(Imagen);
    (VOID)PsSetCreateProcessNotifyRoutine(Proceso, FALSE);
    KeInitializeCallbackRecord(&g_R1); KeInitializeCallbackRecord(&g_R2); KeInitializeCallbackRecord(&g_R3);
    (VOID)KeRegisterBugCheckCallback(&g_R1, AlCaer, NULL, 0, (PUCHAR)"T500Caja");
    (VOID)KeRegisterBugCheckReasonCallback(&g_R2, AlCaer2, KbCallbackAddPages, (PUCHAR)"T500Caja");
    (VOID)KeRegisterBugCheckReasonCallback(&g_R3, AlCaer2, KbCallbackTriageDumpData, (PUCHAR)"T500Caja");
    KeInitializeTimer(&g_Reloj); KeInitializeDpc(&g_Dpc, Latido, NULL);
    t.QuadPart = -5000000; KeSetTimerEx(&g_Reloj, t, 500, &g_Dpc);
    InitializeObjectAttributes(&oa, NULL, OBJ_KERNEL_HANDLE, NULL, NULL);
    if (NT_SUCCESS(PsCreateSystemThread(&h, THREAD_ALL_ACCESS, &oa, NULL, NULL, Hilo, NULL))) ZwClose(h);
    return STATUS_SUCCESS;              /* sin salida: se queda hasta reiniciar */
mal:
    if (g_M) ExFreePoolWithTag(g_M, 'jaC5');
    if (g_Vieja) ExFreePoolWithTag(g_Vieja, 'jaC5');
    for (ULONG i = 0; i < 2; i++) if (g_C[i]) MmUnmapIoSpace(g_C[i], sizeof(CAJA));
    return STATUS_INSUFFICIENT_RESOURCES;
}
