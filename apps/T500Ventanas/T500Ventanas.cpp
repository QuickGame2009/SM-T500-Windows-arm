// T500Ventanas - que la ventana no se quede atras del dedo al moverla o cambiarla de tamano.
// En segundo plano y sin ventana.  Cuando Windows avisa de que se arrastra una, pone el freno del tactil (HimaxSpiTouch, common/t500tactil.h) y le
// pide el movimiento siguiente solo cuando el programa ha acabado con el anterior: SendMessage(WM_NULL) no vuelve hasta entonces.
// Apunta los ultimos arrastres en %LOCALAPPDATA%\T500Ventanas.txt.     T500Ventanas.exe /fuera lo cierra.
#include <windows.h>
#include <winioctl.h>
#include <cstdio>
#include "../../drivers/common/t500tactil.h"
static HANDLE g_Hay; static HWND volatile g_Win;
static bool Pide(HANDLE h, DWORD c, ULONG v) { DWORD n; return DeviceIoControl(h, c, &v, sizeof(v), nullptr, 0, &n, nullptr) != 0; }
static bool Arrastrando(HWND w) { GUITHREADINFO g = { sizeof(g) }; const DWORD t = GetWindowThreadProcessId(w, nullptr); return t && GetGUIThreadInfo(t, &g) && (g.flags & GUI_INMOVESIZE); }
static double Ahora() { LARGE_INTEGER c, f; QueryPerformanceCounter(&c); QueryPerformanceFrequency(&f); return (double)c.QuadPart / f.QuadPart; }
static DWORD WINAPI Lleva(void *)
{
    for (;;) {
        WaitForSingleObject(g_Hay, INFINITE);
        const HWND w = g_Win; if (!w) continue;
        HANDLE h = CreateFileW(L"\\\\.\\T500Tactil", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
        if (h == INVALID_HANDLE_VALUE) continue;
        RECT a, b; GetWindowRect(w, &a); const double t0 = Ahora(); double peor = 0; int n = 0, nada = 0;
        Pide(h, IOCTL_T500TACTIL_FRENO, 1);
        while (Arrastrando(w)) {
            DWORD_PTR r; const double t = Ahora();
            SendMessageTimeoutW(w, WM_NULL, 0, 0, SMTO_ABORTIFHUNG, 1000, &r);
            const double d = Ahora() - t; if (d > peor) peor = d;
            if (Pide(h, IOCTL_T500TACTIL_SIGUE, 200)) n++; else { nada++; Sleep(5); }        // con raton no hay toques: se queda aqui esperando
        }
        CloseHandle(h);         // quita el freno
        GetWindowRect(w, &b); const double s = Ahora() - t0;
        wchar_t p[MAX_PATH]; const DWORD l = GetEnvironmentVariableW(L"LOCALAPPDATA", p, MAX_PATH - 20);
        if (n && l && l < MAX_PATH - 20) {
            wcscat_s(p, L"\\T500Ventanas.txt"); WIN32_FILE_ATTRIBUTE_DATA d; const bool llena = GetFileAttributesExW(p, GetFileExInfoStandard, &d) && d.nFileSizeLow > 64 * 1024;
            if (FILE *f = _wfopen(p, llena ? L"w" : L"a")) {
                char c[100] = "?"; GetClassNameA(w, c, sizeof(c)); SYSTEMTIME q; GetLocalTime(&q);
                fprintf(f, "%02u:%02u:%02u %s, %s: %.1f s, %d toques (%.0f por segundo), %d esperas en vano; lo que mas tardo el programa, %.0f ms\n", q.wHour, q.wMinute, q.wSecond,
                        c, a.right - a.left == b.right - b.left && a.bottom - a.top == b.bottom - b.top ? "mover" : "tamano", s, n, n / (s > .1 ? s : .1), nada, peor * 1000);
                fclose(f);
            }
        }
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
    SetPriorityClass(GetCurrentProcess(), ABOVE_NORMAL_PRIORITY_CLASS);
    if (!SetWinEventHook(EVENT_SYSTEM_MOVESIZESTART, EVENT_SYSTEM_MOVESIZEEND, nullptr, Aviso, 0, 0, WINEVENT_OUTOFCONTEXT)) return 1;
    CloseHandle(CreateThread(nullptr, 0, Lleva, nullptr, 0, nullptr));
    MSG m;
    while (MsgWaitForMultipleObjects(1, &fuera, FALSE, INFINITE, QS_ALLINPUT) != WAIT_OBJECT_0) while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&m);
    return 0;
}
