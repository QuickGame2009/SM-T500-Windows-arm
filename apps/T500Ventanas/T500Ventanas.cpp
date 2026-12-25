// T500Ventanas - que la ventana no se quede atras del dedo al moverla o cambiarla de tamano.
// En segundo plano y sin ventana.  Cuando Windows avisa de que se arrastra una, pone el freno del tactil (HimaxSpiTouch, common/t500tactil.h) y le
// pide el movimiento siguiente solo cuando la ventana ya ha cambiado con el anterior y el programa ha acabado (SendMessage(WM_NULL) no vuelve hasta entonces).
// Edge, al cambiarlo de tamano con el dedo, atiende todos los toques atrasados uno por uno: sin esto se queda segundos atras.  Con raton no pasa.
// Apunta los ultimos arrastres en %LOCALAPPDATA%\T500Ventanas.txt.     T500Ventanas.exe /fuera lo cierra.
#include <windows.h>
#include <winioctl.h>
#include <cstdio>
#include "../../drivers/common/t500tactil.h"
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
static DWORD WINAPI Lleva(void *)
{
    for (;;) {
        WaitForSingleObject(g_Hay, INFINITE);
        const HWND w = g_Win; if (!w) continue;
        char t[300], c[100] = "?"; GetClassNameA(w, c, sizeof(c));
        HANDLE permiso = OpenEventW(SYNCHRONIZE | EVENT_MODIFY_STATE, FALSE, L"Local\\T500Permiso"), enviado = OpenEventW(SYNCHRONIZE | EVENT_MODIFY_STATE, FALSE, L"Local\\T500Enviado");     // T500CuboD3D haciendo de tactil
        HANDLE h = permiso ? INVALID_HANDLE_VALUE : CreateFileW(L"\\\\.\\T500Tactil", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
        if (!permiso && h == INVALID_HANDLE_VALUE) { sprintf_s(t, "%s: no puedo hablar con el tactil: error %lu", c, GetLastError()); Escribe(t); continue; }
        RECT a, b; GetWindowRect(w, &a); const double t0 = Ahora(); double peor = 0; int n = 0, nada = 0;
        // al moverlas no hace falta (va mejor sin freno): solo desde que cambia de tamano
        for (b = a; Arrastrando(w) && b.right - b.left == a.right - a.left && b.bottom - b.top == a.bottom - a.top; GetWindowRect(w, &b)) { if (permiso) SetEvent(permiso); Sleep(4); }
        const bool tamano = Arrastrando(w);
        if (!permiso && tamano) Pide(h, IOCTL_T500TACTIL_FRENO, 1);
        while (Arrastrando(w)) {
            RECT s0, s1; GetWindowRect(w, &s0);
            if (permiso ? (ResetEvent(enviado), SetEvent(permiso), WaitForSingleObject(enviado, 200) == WAIT_OBJECT_0) : Pide(h, IOCTL_T500TACTIL_SIGUE, 200)) n++; else { nada++; Sleep(5); continue; }        // con raton no hay toques: se queda aqui esperando
            DWORD_PTR r; const double e = Ahora();
            do { Sleep(1); GetWindowRect(w, &s1); } while (!memcmp(&s0, &s1, sizeof(s0)) && Ahora() - e < .3 && Arrastrando(w));     // hasta que se note (no se nota si ya esta en el tamano minimo)
            SendMessageTimeoutW(w, WM_NULL, 0, 0, SMTO_ABORTIFHUNG, 1000, &r);
            const double d = Ahora() - e; if (d > peor) peor = d;
        }
        if (permiso) { CloseHandle(permiso); CloseHandle(enviado); } else CloseHandle(h);         // quita el freno
        if (!tamano) continue;
        const double s = Ahora() - t0;
        sprintf_s(t, "%s, cambiar de tamano: %.1f s, %d toques (%.0f por segundo), %d esperas en vano; lo que mas tardo el programa, %.0f ms", c, s, n, n / (s > .1 ? s : .1), nada, peor * 1000);
        Escribe(t);
    }
}
static void CALLBACK Aviso(HWINEVENTHOOK, DWORD e, HWND w, LONG o, LONG, DWORD, DWORD) { if (o != OBJID_WINDOW) return; g_Win = e == EVENT_SYSTEM_MOVESIZESTART ? w : nullptr; if (g_Win) SetEvent(g_Hay); }
int WINAPI wWinMain(HINSTANCE, HINSTANCE, wchar_t *o, int)
{
    HANDLE fuera = CreateEventW(nullptr, TRUE, FALSE, L"Local\\T500VentanasFuera");
    const bool ya = GetLastError() == ERROR_ALREADY_EXISTS;
    if (wcsstr(o, L"/fuera")) { SetEvent(fuera); return 0; }
    if (ya || !fuera) return 0;
    g_Hay = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (HMODULE mm = LoadLibraryA("winmm.dll")) if (auto p = (UINT(WINAPI *)(UINT))GetProcAddress(mm, "timeBeginPeriod")) p(1);
    SetPriorityClass(GetCurrentProcess(), ABOVE_NORMAL_PRIORITY_CLASS);
    if (!SetWinEventHook(EVENT_SYSTEM_MOVESIZESTART, EVENT_SYSTEM_MOVESIZEEND, nullptr, Aviso, 0, 0, WINEVENT_OUTOFCONTEXT)) return 1;
    Escribe("abierto");
    CloseHandle(CreateThread(nullptr, 0, Lleva, nullptr, 0, nullptr));
    MSG m;
    while (MsgWaitForMultipleObjects(1, &fuera, FALSE, INFINITE, QS_ALLINPUT) != WAIT_OBJECT_0) while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&m);
    return 0;
}
