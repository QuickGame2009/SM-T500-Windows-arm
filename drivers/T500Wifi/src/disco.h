/*
 * disco.h - T500Wifi: leer ficheros de C:\Windows\T500Wifi y copiar a la RAM las particiones de ajustes del modem.  Lo incluye nucleo.c.
 * El disco se abre con permiso de lectura y nada mas: aqui no hay ni una sola orden de escribir.
 */
#pragma once
static BOOLEAN DiscoLee(PCSTR Rel, PUCHAR *D, ULONG *N)
{
    WCHAR ruta[200]; UNICODE_STRING us; OBJECT_ATTRIBUTES oa; IO_STATUS_BLOCK io; HANDLE h; FILE_STANDARD_INFORMATION fi; BOOLEAN ok = FALSE;
    *D = NULL; *N = 0;
    if (!NT_SUCCESS(RtlStringCbPrintfW(ruta, sizeof(ruta), FW_CARPETA L"%hs", Rel))) return FALSE;
    for (PWSTR p = ruta; *p; p++) if (*p == L'/') *p = L'\\';
    RtlInitUnicodeString(&us, ruta);
    InitializeObjectAttributes(&oa, &us, OBJ_KERNEL_HANDLE | OBJ_CASE_INSENSITIVE, NULL, NULL);
    if (!NT_SUCCESS(ZwCreateFile(&h, GENERIC_READ | SYNCHRONIZE, &oa, &io, NULL, FILE_ATTRIBUTE_NORMAL, FILE_SHARE_READ, FILE_OPEN, FILE_SYNCHRONOUS_IO_NONALERT | FILE_NON_DIRECTORY_FILE, NULL, 0))) return FALSE;
    if (NT_SUCCESS(ZwQueryInformationFile(h, &io, &fi, sizeof(fi), FileStandardInformation)) && fi.EndOfFile.QuadPart <= 0x4000000) {
        const ULONG n = (ULONG)fi.EndOfFile.QuadPart;
        if (!n) ok = TRUE;
        else if ((*D = (PUCHAR)Pide(n)) != NULL) {
            ok = NT_SUCCESS(ZwReadFile(h, NULL, NULL, NULL, &io, *D, n, NULL, NULL)) && io.Information == n;
            if (ok) *N = n; else { Suelta(*D); *D = NULL; }
        }
    }
    ZwClose(h);
    return ok;
}

static BOOLEAN Lee(HANDLE H, ULONG64 Donde, PVOID D, ULONG N)      /* de 1 MB en 1 MB */
{
    for (ULONG o = 0; o < N; ) {
        LARGE_INTEGER p; IO_STATUS_BLOCK io; const ULONG n = min(N - o, 0x100000);
        p.QuadPart = (LONGLONG)(Donde + o);
        if (!NT_SUCCESS(ZwReadFile(H, NULL, NULL, NULL, &io, (PUCHAR)D + o, n, &p, NULL)) || io.Information != n) return FALSE;
        o += n;
    }
    return TRUE;
}

static BOOLEAN DiscoAjustes(VOID)
{
    PUCHAR t = (PUCHAR)ExAllocatePool2(POOL_FLAG_PAGED, 0x8000, ETIQ); ULONG hay = 0;
    if (!t) return FALSE;
    for (ULONG disco = 0; disco < 4 && !hay; disco++) {
        WCHAR ruta[40]; UNICODE_STRING us; OBJECT_ATTRIBUTES oa; IO_STATUS_BLOCK io; HANDLE h; ULONG num, tam; ULONG64 ent; NTSTATUS st;
        RtlStringCbPrintfW(ruta, sizeof(ruta), L"\\??\\PhysicalDrive%u", disco);
        RtlInitUnicodeString(&us, ruta);
        InitializeObjectAttributes(&oa, &us, OBJ_KERNEL_HANDLE | OBJ_CASE_INSENSITIVE, NULL, NULL);
        st = ZwOpenFile(&h, FILE_READ_DATA | SYNCHRONIZE, &oa, &io, FILE_SHARE_READ | FILE_SHARE_WRITE, FILE_SYNCHRONOUS_IO_NONALERT | FILE_NON_DIRECTORY_FILE);
        if (!NT_SUCCESS(st)) { if (!disco) Log("DISCO: %u no se abre (%08X)", disco, st); continue; }
        if (Lee(h, 0, t, 0x1000) && !memcmp(t + 512, "EFI PART", 8) && (ent = *(ULONG64 *)(t + 584)) < 64 && (num = *(ULONG *)(t + 592)) <= 224 && (tam = *(ULONG *)(t + 596)) == 128 && Lee(h, ent * 512, t, ROUND_TO_PAGES(num * tam))) {
            for (ULONG i = 0; i < num; i++) for (ULONG k = 0; k < ARRAYSIZE(g_Parti); k++) {
                const UCHAR *e = t + i * tam; ULONG64 a = *(const ULONG64 *)(e + 32), z = *(const ULONG64 *)(e + 40); WCHAR nom[37] = { 0 };
                RtlCopyMemory(nom, e + 56, 72);
                if (wcscmp(nom, g_Parti[k].Particion) || g_Parti[k].D || a < 34 || z < a || z - a >= 0x10000) continue;       /* 32 MB como mucho */
                g_Parti[k].N = (ULONG)(z - a + 1) * 512;
                g_Parti[k].D = (PUCHAR)Pide(ROUND_TO_PAGES(g_Parti[k].N));
                if (g_Parti[k].D && !Lee(h, a * 512, g_Parti[k].D, g_Parti[k].N)) { Suelta(g_Parti[k].D); g_Parti[k].D = NULL; }
                Log("DISCO: %ws, %u KB: %s", nom, g_Parti[k].N >> 10, g_Parti[k].D ? "copiada a la RAM" : "NO SE PUEDE LEER");
                if (g_Parti[k].D) hay |= 1u << k;
            }
        }
        ZwClose(h);
    }
    ExFreePoolWithTag(t, ETIQ);
    if ((hay & 7) != 7) { Log("DISCO: faltan particiones del modem (%X): no se arranca", hay); return FALSE; }
    return TRUE;
}
