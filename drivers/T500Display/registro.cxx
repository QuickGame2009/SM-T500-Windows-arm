// registro.cxx - registro en C:\Windows\T500Display.log y guarda de arranque del driver de pantalla del SM-T500.
#include "BDD.hxx"
#define T500_LOG L"\\SystemRoot\\T500Display.log"
#include "../common/t500log.h"
#include "../common/t500prueba.h"

static LONG  g_Lineas;
static WCHAR g_Clave[260];
static BOOLEAN g_DePrueba;           // cargado a mano hasta reiniciar: no toca Paso ni Fallos, que son del instalado

// Solo escribe a PASSIVE_LEVEL; en cualquier otro nivel no hace nada.  Como mucho 500 lineas por carga.
VOID T5Log(_In_ PCSTR Fmt, ...)
{
    CHAR b[400];
    va_list a;
    if (KeGetCurrentIrql() != PASSIVE_LEVEL || InterlockedIncrement(&g_Lineas) > 500) return;
    va_start(a, Fmt);
    RtlStringCbVPrintfA(b, sizeof(b), Fmt, a);
    va_end(a);
    Log("%s", b);
}

static HANDLE Abrir(ACCESS_MASK Acceso, PCWSTR Clave = g_Clave)
{
    UNICODE_STRING us;
    OBJECT_ATTRIBUTES oa;
    HANDLE h = NULL;
    RtlInitUnicodeString(&us, Clave);
    InitializeObjectAttributes(&oa, &us, OBJ_KERNEL_HANDLE | OBJ_CASE_INSENSITIVE, NULL, NULL);
    return NT_SUCCESS(ZwOpenKey(&h, Acceso, &oa)) ? h : NULL;
}

static ULONG Leer(HANDLE h, _In_ PCWSTR Nombre, _In_ ULONG Defecto)
{
    UCHAR b[sizeof(KEY_VALUE_PARTIAL_INFORMATION) + sizeof(ULONG)];
    KEY_VALUE_PARTIAL_INFORMATION* v = reinterpret_cast<KEY_VALUE_PARTIAL_INFORMATION*>(b);
    UNICODE_STRING us;
    ULONG n, r = Defecto;
    if (!h) return Defecto;
    RtlInitUnicodeString(&us, Nombre);
    if (NT_SUCCESS(ZwQueryValueKey(h, &us, KeyValuePartialInformation, v, sizeof(b), &n)) && v->Type == REG_DWORD && v->DataLength == 4)
        RtlCopyMemory(&r, v->Data, sizeof(r));
    ZwClose(h);
    return r;
}

ULONG T5Param(_In_ PCWSTR Nombre, _In_ ULONG Defecto) { return Leer(Abrir(KEY_READ), Nombre, Defecto); }
extern "C" ULONG T5ParamC(_In_ PCWSTR Nombre, _In_ ULONG Defecto) { return T5Param(Nombre, Defecto); }      // para completa.c

// Para las pruebas: HKLM\SOFTWARE\T500Display, que la instalacion no toca.
ULONG T5Prueba(_In_ PCWSTR Nombre, _In_ ULONG Defecto) { return Leer(Abrir(KEY_READ, L"\\Registry\\Machine\\SOFTWARE\\T500Display"), Nombre, Defecto); }

// Al encender, Windows a veces no deja vaciar el registro al disco.  Entonces la marca de "a medio cargar" va en un fichero.
extern "C" NTSYSAPI NTSTATUS NTAPI ZwDeleteFile(_In_ POBJECT_ATTRIBUTES);
extern "C" NTSYSAPI NTSTATUS NTAPI ZwFlushBuffersFile(_In_ HANDLE, _Out_ PIO_STATUS_BLOCK);
static UNICODE_STRING g_Marca = RTL_CONSTANT_STRING(L"\\SystemRoot\\T500Display.paso");
static NTSTATUS MarcaPoner(VOID)
{
    OBJECT_ATTRIBUTES oa;
    IO_STATUS_BLOCK io;
    HANDLE h;
    NTSTATUS st;
    CHAR c = '1';
    InitializeObjectAttributes(&oa, &g_Marca, OBJ_KERNEL_HANDLE | OBJ_CASE_INSENSITIVE, NULL, NULL);
    st = ZwCreateFile(&h, GENERIC_WRITE | SYNCHRONIZE, &oa, &io, NULL, FILE_ATTRIBUTE_NORMAL, 0, FILE_OVERWRITE_IF, FILE_SYNCHRONOUS_IO_NONALERT | FILE_WRITE_THROUGH | FILE_NON_DIRECTORY_FILE, NULL, 0);
    if (!NT_SUCCESS(st)) return st;
    st = ZwWriteFile(h, NULL, NULL, NULL, &io, &c, 1, NULL, NULL);
    if (NT_SUCCESS(st)) st = ZwFlushBuffersFile(h, &io);
    ZwClose(h);
    return st;
}
static BOOLEAN MarcaHay(VOID)
{
    OBJECT_ATTRIBUTES oa;
    FILE_NETWORK_OPEN_INFORMATION f;
    InitializeObjectAttributes(&oa, &g_Marca, OBJ_KERNEL_HANDLE | OBJ_CASE_INSENSITIVE, NULL, NULL);
    return NT_SUCCESS(ZwQueryFullAttributesFile(&oa, &f));
}
static VOID MarcaQuitar(VOID)
{
    OBJECT_ATTRIBUTES oa;
    if (g_DePrueba) return;
    InitializeObjectAttributes(&oa, &g_Marca, OBJ_KERNEL_HANDLE | OBJ_CASE_INSENSITIVE, NULL, NULL);
    ZwDeleteFile(&oa);
}

static BOOLEAN g_SinCompleta;        // la vez anterior se corto con la tarjeta entera: esta, la de siempre
static NTSTATUS g_Vaciar;            // lo ultimo que contesto ZwFlushKey
static BOOLEAN Guardar(_In_ PCWSTR Nombre, _In_ ULONG N)
{
    UNICODE_STRING us;
    if (g_DePrueba) return TRUE;
    HANDLE h = Abrir(KEY_READ | KEY_WRITE);
    BOOLEAN ok;
    if (!h) return FALSE;
    RtlInitUnicodeString(&us, Nombre);
    g_Vaciar = ZwSetValueKey(h, &us, 0, REG_DWORD, &N, sizeof(N));
    if (NT_SUCCESS(g_Vaciar)) g_Vaciar = ZwFlushKey(h);
    ok = NT_SUCCESS(g_Vaciar);
    ZwClose(h);
    return ok;
}

VOID T5Una(_In_ PCWSTR Nombre) { Guardar(Nombre, 0); }
BOOLEAN T5Paso(_In_ ULONG N) { if (!N) MarcaQuitar(); return Guardar(L"Paso", N); }

// \Device\T500Gpu, el driver de la GPU
static NTSTATUS GpuEsta(VOID)
{
    UNICODE_STRING n = RTL_CONSTANT_STRING(L"\\Device\\T500Gpu");
    OBJECT_ATTRIBUTES oa;
    IO_STATUS_BLOCK io;
    HANDLE h;
    InitializeObjectAttributes(&oa, &n, OBJ_KERNEL_HANDLE | OBJ_CASE_INSENSITIVE, NULL, NULL);
    const NTSTATUS st = ZwCreateFile(&h, GENERIC_READ | SYNCHRONIZE, &oa, &io, NULL, FILE_ATTRIBUTE_NORMAL, FILE_SHARE_READ | FILE_SHARE_WRITE, FILE_OPEN, FILE_NON_DIRECTORY_FILE, NULL, 0);
    if (NT_SUCCESS(st)) ZwClose(h);
    return st;
}
// Al encender no se puede esperar aqui: Windows carga los drivers de uno en uno, y mientras este espera T500Gpu no llega (medido el 24-dic: 8 s y nada).
// Basta con que este instalado; al que le toca esperar es al primer programa que use la GPU (Puerta, en T500Dibujo.c).
static BOOLEAN GpuVendra(VOID)
{
    const NTSTATUS st = GpuEsta();
    if (NT_SUCCESS(st)) return TRUE;
    const ULONG ini = Leer(Abrir(KEY_READ, L"\\Registry\\Machine\\SYSTEM\\CurrentControlSet\\Services\\T500Gpu"), L"Start", 4);
    if (ini < 4 && KeQueryInterruptTime() < 120ULL * 10000000) { T5Log("T500Gpu aun no esta (%08X), pero esta instalado (Start %u): vendra detras", st, ini); return TRUE; }
    T5Log("T500Gpu no esta (%08X, Start %u): la pantalla de siempre", st, ini);
    return FALSE;
}
ULONG T5Completa(VOID)
{
    const ULONG c = T5Param(L"Completa", 0);
    if (!c || g_SinCompleta || (c == 2 && !GpuVendra())) return 0;
    return c;
}

// Lleva un rato pintando sin problemas: la proxima vez se puede cargar otra vez.
VOID T5Estable(VOID)
{
    if (g_Completa) {
        const NTSTATUS st = GpuEsta();
        if (!NT_SUCCESS(st)) { T5Log("un rato pintando, pero T500Gpu no ha llegado (%08X): no se da por bueno", st); return; }
    }
    T5Paso(0);
    Guardar(L"Fallos", 0);
    if (g_Completa) Guardar(L"CompletaCortes", 0);
    T5Log("un rato pintando: va bien");
}

// La DLL de Direct3D, en la clave de la tarjeta: puesta con la tarjeta entera y quitada con la de siempre
VOID T5Dll(_In_ DEVICE_OBJECT* Pdo)
{
    static const WCHAR D[] = L"T500D3D.dll\0T500D3D.dll\0T500D3D.dll\0", S[] = L"<>\0T500D3D.dll\0T500D3D.dll\0", I[] = L"T500D3D\0";
    UNICODE_STRING a = RTL_CONSTANT_STRING(L"UserModeDriverName"), b = RTL_CONSTANT_STRING(L"InstalledDisplayDrivers");
    HANDLE h;
    NTSTATUS st = IoOpenDeviceRegistryKey(Pdo, PLUGPLAY_REGKEY_DRIVER, KEY_READ | KEY_WRITE, &h);
    if (!NT_SUCCESS(st)) { T5Log("clave de la tarjeta: %08X", st); return; }
    if (g_Completa) { const BOOLEAN sin = T5Param(L"SinNueve", 0) != 0;      /* la primera es la de Direct3D 9 */
        st = ZwSetValueKey(h, &a, 0, REG_MULTI_SZ, (PVOID)(sin ? S : D), sin ? sizeof(S) : sizeof(D)); ZwSetValueKey(h, &b, 0, REG_MULTI_SZ, (PVOID)I, sizeof(I)); }
    else if (g_SinCompleta || T5Param(L"Completa", 0) == 2) { ZwDeleteValueKey(h, &a); ZwDeleteValueKey(h, &b); }
    ZwClose(h);
}

// Antes de registrarse en dxgkrnl.  Si dice que no, el driver no se carga y Windows sigue con BasicDisplay.
//   Arranque: 0 = no se carga al encender, solo a mano pasados EsperaMin segundos; 1 = se prueba UNA vez en el proximo arranque
//             (se pone a 0 antes de cargar: si sale en negro, basta apagar y encender); 2 = siempre.
//   Paso:     1 mientras no se sabe si va bien.  Si al cargar sigue a 1, la vez anterior se corto: este arranque va sin el driver.
//   Fallos:   cortes seguidos; con 3 no se vuelve a cargar hasta reinstalarlo.
BOOLEAN T5Permiso(_In_ UNICODE_STRING* Servicio)
{
    ULONG s = (ULONG)(KeQueryInterruptTime() / 10000000), min, paso, arranque, fallos;
    if (!NT_SUCCESS(RtlStringCbPrintfW(g_Clave, sizeof(g_Clave), L"%wZ\\Parameters", Servicio))) return FALSE;
    if (T500DePrueba(Servicio)) { g_DePrueba = TRUE; T5Log("---- T500Display DE PRUEBA (video-dpu), a los %u s; al reiniciar vuelve el instalado ----", s); return TRUE; }
    min = T5Param(L"EsperaMin", 120);
    paso = T5Param(L"Paso", 0) | (MarcaHay() ? 2 : 0);
    fallos = T5Param(L"Fallos", 0);
    arranque = T5Param(L"Arranque", 0);
    T5Log("---- T500Display: carga a los %u s de encender (Arranque %u, Paso %u, Fallos %u) ----", s, arranque, paso, fallos);
    if (fallos >= 3) { T5Log("tres cortes seguidos: no se carga hasta reinstalarlo"); return FALSE; }
    if (paso && T5Param(L"Completa", 0) == 2) {
        const ULONG n = T5Param(L"CompletaCortes", 0) + 1;
        g_SinCompleta = TRUE;
        Guardar(L"CompletaCortes", n);
        T5Log("la vez anterior, con la tarjeta entera, no acabo bien (van %u): esta vez, la pantalla de siempre", n);
        if (n >= 3) { Guardar(L"Completa", 0); T5Log("tres seguidas: se quita la tarjeta entera"); }
        MarcaQuitar();
    }
    else if (paso) {
        T5Log("la vez anterior no acabo bien: esta vez no se carga");
        Guardar(L"Fallos", fallos + 1);
        T5Paso(0);
        return FALSE;
    }
    if (s < min) {
        if (!arranque) { T5Log("no se carga al encender (Arranque 0): Windows sigue con BasicDisplay"); return FALSE; }
        if (arranque == 1 && !Guardar(L"Arranque", 0)) { T5Log("no puedo apuntar la prueba de arranque: no se carga"); return FALSE; }
    }
    if (!T5Paso(1)) {
        const NTSTATUS v = g_Vaciar, m = MarcaPoner();
        T5Log("el registro no se puede vaciar al disco (%08X): la marca va en un fichero (%08X)", v, m);
        Guardar(L"Paso", 0);
        if (!NT_SUCCESS(m)) { MarcaQuitar(); T5Log("no puedo guardar la marca: no se carga"); return FALSE; }
    }
    Espera(1);
    return TRUE;
}
