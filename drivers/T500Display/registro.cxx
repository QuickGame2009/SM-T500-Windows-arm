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

// Para las pruebas: HKLM\SOFTWARE\T500Display, que la instalacion no toca.
ULONG T5Prueba(_In_ PCWSTR Nombre, _In_ ULONG Defecto) { return Leer(Abrir(KEY_READ, L"\\Registry\\Machine\\SOFTWARE\\T500Display"), Nombre, Defecto); }

static BOOLEAN Guardar(_In_ PCWSTR Nombre, _In_ ULONG N)
{
    UNICODE_STRING us;
    if (g_DePrueba) return TRUE;
    HANDLE h = Abrir(KEY_READ | KEY_WRITE);
    BOOLEAN ok;
    if (!h) return FALSE;
    RtlInitUnicodeString(&us, Nombre);
    ok = NT_SUCCESS(ZwSetValueKey(h, &us, 0, REG_DWORD, &N, sizeof(N))) && NT_SUCCESS(ZwFlushKey(h));
    ZwClose(h);
    return ok;
}

BOOLEAN T5Paso(_In_ ULONG N) { return Guardar(L"Paso", N); }

// Lleva un rato pintando sin problemas: la proxima vez se puede cargar otra vez.
VOID T5Estable(VOID)
{
    Guardar(L"Paso", 0);
    Guardar(L"Fallos", 0);
    T5Log("90 s pintando: va bien");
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
    paso = T5Param(L"Paso", 0);
    fallos = T5Param(L"Fallos", 0);
    arranque = T5Param(L"Arranque", 0);
    T5Log("---- T500Display: carga a los %u s de encender (Arranque %u, Paso %u, Fallos %u) ----", s, arranque, paso, fallos);
    if (fallos >= 3) { T5Log("tres cortes seguidos: no se carga hasta reinstalarlo"); return FALSE; }
    if (paso) {
        T5Log("la vez anterior no acabo bien: esta vez no se carga");
        Guardar(L"Fallos", fallos + 1);
        T5Paso(0);
        return FALSE;
    }
    if (s < min) {
        if (!arranque) { T5Log("no se carga al encender (Arranque 0): Windows sigue con BasicDisplay"); return FALSE; }
        if (arranque == 1 && !Guardar(L"Arranque", 0)) { T5Log("no puedo apuntar la prueba de arranque: no se carga"); return FALSE; }
    }
    if (!T5Paso(1)) { T5Log("no puedo guardar el paso: no se carga"); return FALSE; }
    Espera(1);
    return TRUE;
}
