// Compilar con -Wl,--subsystem,windows (-mwindows no basta con zig: sale una ventana de consola y, al cerrarla, se cierra el programa).
// T500Ventanas - que la ventana no se quede atras del dedo al moverla o cambiarla de tamano.
// En segundo plano y sin ventana.  Cuando Windows avisa de que se arrastra una, pone el freno del tactil (HimaxSpiTouch, common/t500tactil.h) y le
// pide el movimiento siguiente solo cuando la ventana ya ha cambiado con el anterior y el programa ha acabado (SendMessage(WM_NULL) no vuelve hasta entonces).
// Edge, al cambiarlo de tamano con el dedo, atiende todos los toques atrasados uno por uno: sin esto se queda segundos atras.  Con raton no pasa.
// Apunta los ultimos arrastres en %LOCALAPPDATA%\T500Ventanas.txt.     T500Ventanas.exe /fuera lo cierra.
#include <windows.h>
#include <winioctl.h>
#include <cstdio>
#include <dwmapi.h>
#include "../../drivers/common/t500tactil.h"
#ifndef MODO
#define MODO 0
#endif
static HANDLE g_Hay; static HWND volatile g_Win;
static bool Pide(HANDLE h, DWORD c, ULONG v) { DWORD n; return DeviceIoControl(h, c, &v, sizeof(v), nullptr, 0, &n, nullptr) != 0; }
static bool Arrastrando(HWND w) { GUITHREADINFO g = { sizeof(g) }; const DWORD t = GetWindowThreadProcessId(w, nullptr); return t && GetGUIThreadInfo(t, &g) && (g.flags & GUI_INMOVESIZE); }
static double Ahora() { LARGE_INTEGER c, f; QueryPerformanceCounter(&c); QueryPerformanceFrequency(&f); return (double)c.QuadPart / f.QuadPart; }
static void Escribe(const char *t)
{
    wchar_t p[MAX_PATH]; const DWORD l = GetEnvironmentVariableW(L"LOCALAPPDATA", p, MAX_PATH - 20); if (!l || l >= MAX_PATH - 20) return;
    wcscat_s(p, L"\\T500Ventanas.txt"); WIN32_FILE_ATTRIBUTE_DATA d; const bool llena = GetFileAttributesExW(p, GetFileExInfoStandard, &d) && d.nFileSizeLow > 64 * 1024;
    if (FILE *f = _wfopen(p, llena ? L"w" : L"a")) { SYSTEMTIME q; GetLocalTime(&q); fprintf(f, "%02u:%02u:%02u %s\n", q.wHour, q.wMinute, q.wSecond, t); fclose(f); }
}
// como tratar a las que no son Edge: C:\Windows\T500Gpu\modo.txt (se mira en cada arrastre).  0 = sin freno, 1 = igual que Edge (medido con el Bloc de notas: de 50-327 ms de retraso a 8-11), 2 = ademas un fotograma para pintarse (peor), 3 = la mitad de los toques, a ritmo fijo y sin esperar a la ventana
static int Modo() { wchar_t p[MAX_PATH]; GetModuleFileNameW(nullptr, p, MAX_PATH); wchar_t *b = wcsrchr(p, L'\\'); if (!b || b - p > MAX_PATH - 12) return MODO; wcscpy(b, L"\\modo.txt"); int c = 0; if (FILE *f = _wfopen(p, L"r")) { c = fgetc(f); fclose(f); } return c >= '0' && c <= '3' ? c - '0' : MODO; }
static LONG WINAPI Revienta(EXCEPTION_POINTERS *e)
{
    HMODULE m = nullptr; char n[MAX_PATH] = "?", t[400]; void *d = e->ExceptionRecord->ExceptionAddress;
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (const char *)d, &m)) GetModuleFileNameA(m, n, sizeof(n));
    sprintf_s(t, "FALLO %08lX en %s + %llX", e->ExceptionRecord->ExceptionCode, n, (unsigned long long)((char *)d - (char *)m)); Escribe(t);
    return EXCEPTION_EXECUTE_HANDLER;
}
// el que se abre solo: tiene siempre abierto al que trabaja
static int Vigila(HANDLE fuera)
{
    wchar_t yo[MAX_PATH], o[MAX_PATH + 20]; GetModuleFileNameW(nullptr, yo, MAX_PATH); swprintf_s(o, L"\"%s\" /trabaja", yo); Escribe("abierto");
    for (;;) {
        STARTUPINFOW si = { sizeof(si) }; PROCESS_INFORMATION p;
        if (!CreateProcessW(yo, o, nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &p)) { char t[80]; sprintf_s(t, "no puedo abrir al que trabaja: %lu", GetLastError()); Escribe(t); return 2; }
        CloseHandle(p.hThread); HANDLE q[2] = { fuera, p.hProcess }; const double t0 = Ahora();
        if (WaitForMultipleObjects(2, q, FALSE, INFINITE) == WAIT_OBJECT_0) { CloseHandle(p.hProcess); return 0; }
        DWORD c = 0; GetExitCodeProcess(p.hProcess, &c); CloseHandle(p.hProcess);
        char t[100]; sprintf_s(t, "se ha cerrado a los %.0f s, codigo %08lX: lo vuelvo a abrir", Ahora() - t0, c); Escribe(t);
        if (WaitForSingleObject(fuera, Ahora() - t0 < 5 ? 5000 : 200) == WAIT_OBJECT_0) return 0;
    }
}
// Las que no son Edge se saltan solas los toques viejos: a esas, nunca mas de 40 ms sin un toque.  Si tardan en pintarse y Windows no recibe ninguno, da el dedo por levantado y luego lo vuelve a coger
#define CORAZON .04
static DWORD WINAPI Lleva(void *)
{
    double acabo = 0; HWND ultima = nullptr;
    for (;;) {
        WaitForSingleObject(g_Hay, INFINITE);
        const HWND w = g_Win; if (!w) continue;
        char t[300], c[100] = "?"; GetClassNameA(w, c, sizeof(c));
        const bool edge = !strncmp(c, "Chrome_WidgetWin", 16) || !strcmp(c, "T500Lenta");        // Edge, Chrome, Steam...
        const int modo = edge ? 1 : Modo(); if (!modo) continue;
        HANDLE permiso = OpenEventW(SYNCHRONIZE | EVENT_MODIFY_STATE, FALSE, L"Local\\T500Permiso"), enviado = OpenEventW(SYNCHRONIZE | EVENT_MODIFY_STATE, FALSE, L"Local\\T500Enviado");     // T500CuboD3D haciendo de tactil
        HANDLE h = permiso ? INVALID_HANDLE_VALUE : CreateFileW(L"\\\\.\\T500Tactil", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
        if (!permiso && h == INVALID_HANDLE_VALUE) { sprintf_s(t, "%s: no puedo hablar con el tactil: error %lu", c, GetLastError()); Escribe(t); continue; }
        RECT a, b; GetWindowRect(w, &a); const double t0 = Ahora(); double callado = 0, pedido = 0, peor = 0, media = .04, golpes = 0; const double vuelve = w == ultima ? t0 - acabo : 9; int n = 0, nada = 0, igual = 0;
        // al moverlas no hace falta (va mejor sin freno): solo desde que cambia de tamano
        for (b = a; Arrastrando(w) && b.right - b.left == a.right - a.left && b.bottom - b.top == a.bottom - a.top; GetWindowRect(w, &b)) { if (permiso) SetEvent(permiso); Sleep(4); }
        const bool tamano = Arrastrando(w);
        if (!permiso && tamano) Pide(h, IOCTL_T500TACTIL_FRENO, 1);
        while (Arrastrando(w)) {
            RECT s0, s1; GetWindowRect(w, &s0); { const double a0 = Ahora(); if (pedido && a0 - pedido > callado) callado = a0 - pedido; }
            if (permiso ? (ResetEvent(enviado), SetEvent(permiso), WaitForSingleObject(enviado, 200) == WAIT_OBJECT_0) : Pide(h, IOCTL_T500TACTIL_SIGUE, 200)) n++; else { nada++; Sleep(5); continue; }        // con raton no hay toques: se queda aqui esperando
            if (modo == 3) { pedido = Ahora(); Sleep(12); continue; }        // el tactil manda 117 por segundo y la pantalla pinta 60
            DWORD_PTR r; const double e = Ahora(); double tope = media * 2.5 < .03 ? .03 : media * 2.5 > .25 ? .25 : media * 2.5; if (!edge && tope > CORAZON) tope = CORAZON; pedido = e;
            do { Sleep(1); GetWindowRect(w, &s1); } while (!memcmp(&s0, &s1, sizeof(s0)) && Ahora() - e < tope && Arrastrando(w));     // hasta que se note; si el dedo va en una direccion que no cambia el tamano, no se nota nunca
            if (memcmp(&s0, &s1, sizeof(s0))) media += (Ahora() - e - media) * .2; else { igual++; golpes += Ahora() - e; }
            if (edge) SendMessageTimeoutW(w, WM_NULL, 0, 0, SMTO_ABORTIFHUNG, 1000, &r); else { const double q = CORAZON - (Ahora() - e); if (q > .001) SendMessageTimeoutW(w, WM_NULL, 0, 0, SMTO_ABORTIFHUNG, (UINT)(q * 1000), &r); }
            if (modo == 2) DwmFlush();
            const double d = Ahora() - e; if (d > peor) peor = d;
        }
        if (permiso) { CloseHandle(permiso); CloseHandle(enviado); } else CloseHandle(h);         // quita el freno
        acabo = Ahora(); ultima = w;
        if (!tamano) continue;
        const double s = Ahora() - t0;
        sprintf_s(t, "%s, cambiar de tamano: %.1f s, %d toques (%.0f por segundo), %d esperas en vano; %.0f ms por cambio, el peor %.0f; %d sin cambiar nada (%.0f ms perdidos); lo mas sin toques %.0f ms%s", c, s, n, n / (s > .1 ? s : .1), nada, media * 1000, peor * 1000, igual, golpes * 1000, callado * 1000, vuelve < .4 ? "; SE HABIA SOLTADO justo antes" : "");
        Escribe(t);
    }
}
static void CALLBACK Aviso(HWINEVENTHOOK, DWORD e, HWND w, LONG o, LONG, DWORD, DWORD) { if (o != OBJID_WINDOW) return; g_Win = e == EVENT_SYSTEM_MOVESIZESTART ? w : nullptr; if (g_Win) SetEvent(g_Hay); }
int WINAPI wWinMain(HINSTANCE, HINSTANCE, wchar_t *o, int)
{
    HANDLE fuera = CreateEventW(nullptr, TRUE, FALSE, L"Local\\T500VentanasFuera");
    const bool ya = GetLastError() == ERROR_ALREADY_EXISTS;
    if (wcsstr(o, L"/fuera")) { SetEvent(fuera); return 0; }
    if (!fuera) return 0;
    if (!wcsstr(o, L"/trabaja")) return ya ? 0 : Vigila(fuera);
    SetUnhandledExceptionFilter(Revienta);
    g_Hay = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (HMODULE mm = LoadLibraryA("winmm.dll")) if (auto p = (UINT(WINAPI *)(UINT))GetProcAddress(mm, "timeBeginPeriod")) p(1);
    SetPriorityClass(GetCurrentProcess(), ABOVE_NORMAL_PRIORITY_CLASS);
    if (!SetWinEventHook(EVENT_SYSTEM_MOVESIZESTART, EVENT_SYSTEM_MOVESIZEEND, nullptr, Aviso, 0, 0, WINEVENT_OUTOFCONTEXT)) return 1;
    CloseHandle(CreateThread(nullptr, 0, Lleva, nullptr, 0, nullptr));
    MSG m;
    while (MsgWaitForMultipleObjects(1, &fuera, FALSE, INFINITE, QS_ALLINPUT) != WAIT_OBJECT_0) while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&m);
    return 0;
}
