/*
 * fw.h - T500Dsp: cargar el firmware del ADSP y arrancarlo.  Lo incluye dsp.c.
 * TrustZone lo comprueba (PAS id 1) y lo pone en marcha, igual que con Venus.  Ficheros de la propia tablet: C:\Windows\T500Dsp\adsp.*
 * Referencias (Linux): drivers/remoteproc/qcom_q6v5_pas.c, drivers/soc/qcom/mdt_loader.c
 */
#pragma once
#define ETIQ     'psDT'
#ifndef FW_NOMBRE
#define FW_NOMBRE  L"adsp"
#define FW_CARPETA L"\\SystemRoot\\T500Dsp\\"
#define FW_SESION  L"T500Dsp"
#define PAS_ADSP 1
#define FW_FIS   0x53800000ull          /* pil_adsp_region del DT de la tablet; reservada en el mapa de memoria de la UEFI */
#define FW_TAM   0x1E00000u
#endif
#define VLVL     0x6C766C76             /* "vlvl": nivel de tension */
#define LPI_CX   0x636C7772             /* "rwlc" */
#define LPI_MX   0x6D6C7772             /* "rwlm" */

typedef struct { ULONG Tipo, Off, Vir, Fis, TamF, TamM, Flags, Alin; } PHDR;
static PUCHAR g_Meta; static ULONG g_MetaTam; static BOOLEAN g_Pas, g_EnMarcha;

static PUCHAR Leer(PCWSTR Nombre, ULONG *Tam)
{
    WCHAR ruta[120]; UNICODE_STRING us; OBJECT_ATTRIBUTES oa; IO_STATUS_BLOCK io; HANDLE h; FILE_STANDARD_INFORMATION fi; PUCHAR b = NULL;
    *Tam = 0;
    if (!NT_SUCCESS(RtlStringCbPrintfW(ruta, sizeof(ruta), FW_CARPETA L"%ws", Nombre))) return NULL;
    RtlInitUnicodeString(&us, ruta);
    InitializeObjectAttributes(&oa, &us, OBJ_KERNEL_HANDLE | OBJ_CASE_INSENSITIVE, NULL, NULL);
    if (!NT_SUCCESS(ZwCreateFile(&h, GENERIC_READ | SYNCHRONIZE, &oa, &io, NULL, FILE_ATTRIBUTE_NORMAL, FILE_SHARE_READ, FILE_OPEN,
                                 FILE_SYNCHRONOUS_IO_NONALERT, NULL, 0))) { Log("FW: no encuentro %ws", Nombre); return NULL; }
    if (NT_SUCCESS(ZwQueryInformationFile(h, &io, &fi, sizeof(fi), FileStandardInformation)) && fi.EndOfFile.QuadPart > 0 && fi.EndOfFile.QuadPart <= FW_TAM) {
        ULONG n = (ULONG)fi.EndOfFile.QuadPart;
        b = (PUCHAR)ExAllocatePool2(POOL_FLAG_PAGED, n, ETIQ);
        if (b && (!NT_SUCCESS(ZwReadFile(h, NULL, NULL, NULL, &io, b, n, NULL, NULL)) || io.Information != n)) { ExFreePoolWithTag(b, ETIQ); b = NULL; }
        if (b) *Tam = n;
    }
    ZwClose(h);
    if (!b) Log("FW: no puedo leer %ws", Nombre);
    return b;
}

static BOOLEAN CargarSegmentos(const PHDR *ph, ULONG n, ULONG base)
{
    PHYSICAL_ADDRESS pa; PUCHAR m; BOOLEAN ok = TRUE; ULONG total = 0;
    pa.QuadPart = FW_FIS;
    m = (PUCHAR)MmMapIoSpaceEx(pa, FW_TAM, PAGE_READWRITE | PAGE_WRITECOMBINE);
    if (!m) { Log("FW: no se puede mapear la zona del " QUIEN); return FALSE; }
    RtlZeroMemory(m, FW_TAM);
    for (ULONG i = 0; i < n && ok; i++) {
        WCHAR nom[20]; PUCHAR d; ULONG t, off;
        if (ph[i].Tipo != 1 || ((ph[i].Flags >> 24) & 7) == 2 || !ph[i].TamM) continue;
        off = ph[i].Fis - base;
        if (off >= FW_TAM || ph[i].TamM > FW_TAM - off || ph[i].TamF > ph[i].TamM) { Log("FW: el segmento %u no cabe", i); ok = FALSE; break; }
        if (!ph[i].TamF) continue;
        RtlStringCbPrintfW(nom, sizeof(nom), FW_NOMBRE L".b%02u", i);
        d = Leer(nom, &t);
        if (!d) { ok = FALSE; break; }
        if (t != ph[i].TamF) { Log("FW: el segmento %u mide %u y deberia medir %u", i, t, ph[i].TamF); ok = FALSE; }
        else { RtlCopyMemory(m + off, d, t); total += t; }
        ExFreePoolWithTag(d, ETIQ);
    }
    Dsb();
    MmUnmapIoSpace(m, FW_TAM);
    if (ok) Log("FW: %u KB copiados", total >> 10);
    return ok;
}

/* Siempre desde el nucleo 0: TrustZone lo pide asi */
static BOOLEAN FwArrancar(VOID)
{
    ULONG t, n, base = 0xFFFFFFFF, lhash = 0; PUCHAR mdt; const PHDR *ph; BOOLEAN ok = FALSE; PHYSICAL_ADDRESS alto, cero; ULONG64 res = 0; LONG e;
    cero.QuadPart = 0; alto.QuadPart = 0xFFFFFFFF;
    mdt = Leer(FW_NOMBRE L".mdt", &t);
    if (!mdt) return FALSE;
    n = t >= 52 ? *(USHORT *)(mdt + 44) : 0;
    ph = (const PHDR *)(mdt + 52);
    if (t < 52 || *(ULONG *)mdt != 0x464C457F || mdt[4] != 1 || *(ULONG *)(mdt + 28) != 52 || n < 3 || 52 + n * sizeof(PHDR) > t) { Log("FW: el .mdt no vale"); goto fin; }
    for (ULONG i = 1; i < n; i++) {
        if (((ph[i].Flags >> 24) & 7) == 2) { lhash = ph[i].TamF; continue; }
        if (ph[i].Tipo == 1 && ph[i].TamM && ph[i].Fis < base) base = ph[i].Fis;
    }
    if (!lhash || lhash > t || ph[0].TamF != t - lhash) { Log("FW: cabeceras del .mdt no esperadas (%u + %u, %u)", ph[0].TamF, lhash, t); goto fin; }
    g_MetaTam = ROUND_TO_PAGES(t);
    g_Meta = (PUCHAR)MmAllocateContiguousMemorySpecifyCache(g_MetaTam, cero, alto, cero, MmWriteCombined);
    if (!g_Meta) { Log("FW: sin memoria para la firma"); goto fin; }
    RtlCopyMemory(g_Meta, mdt, t);
    Dsb();
    e = Scm(SCM_FN(SVC_PIL, 1), 0x82, PAS_ADSP, (ULONG64)MmGetPhysicalAddress(g_Meta).QuadPart, 0, &res);
    if (e != 0 || res != 0) { Log("TZ: firma rechazada (%d, %d)", e, (LONG)res); goto fin; }
    g_Pas = TRUE;
    e = Scm(SCM_FN(SVC_PIL, 2), 3, PAS_ADSP, FW_FIS, FW_TAM, &res);
    if (e != 0 || res != 0) { Log("TZ: preparar memoria: %d, %d", e, (LONG)res); goto fin; }
    if (!CargarSegmentos(ph, n, base)) goto fin;
    Log("TZ: firma aceptada, arrancando el " QUIEN "...");
    e = Scm1(SCM_FN(SVC_PIL, 5), PAS_ADSP, &res);
    ok = g_EnMarcha = e == 0 && res == 0;
    Log("TZ: %s (%d, %d)", ok ? QUIEN " EN MARCHA" : "no arranca", e, (LONG)res);
fin:
    ExFreePoolWithTag(mdt, ETIQ);
    return ok;
}

/* UNA SOLA VEZ POR ARRANQUE DE WINDOWS, y no se para nunca: al arrancarlo por segunda vez la tablet se reinicio (26-dic 14:10).  En Linux,
 * en esta misma tablet, tampoco se recupera de un reinicio.  Se apunta en una clave que Windows olvida al apagar. */
static BOOLEAN FwEstreno(VOID)
{
    UNICODE_STRING us = RTL_CONSTANT_STRING(L"\\Registry\\Machine\\SYSTEM\\CurrentControlSet\\Services\\" FW_SESION L"\\Sesion");
    OBJECT_ATTRIBUTES oa; HANDLE h; ULONG disp = 0;
    InitializeObjectAttributes(&oa, &us, OBJ_KERNEL_HANDLE | OBJ_CASE_INSENSITIVE, NULL, NULL);
    if (!NT_SUCCESS(ZwCreateKey(&h, KEY_READ | KEY_WRITE, &oa, 0, NULL, REG_OPTION_VOLATILE, &disp))) { Log("no se pudo crear la clave de sesion"); return FALSE; }
    ZwClose(h);
    if (disp == REG_OPENED_EXISTING_KEY) Log("el " QUIEN " ya se ha arrancado desde que se encendio la tablet: reiniciala");
    return disp != REG_OPENED_EXISTING_KEY;
}
