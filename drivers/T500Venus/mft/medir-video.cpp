// medir-video.exe video.mp4 [segundos] - abre el video en el reproductor de Windows y apunta, cada segundo, quien gasta CPU, cuantas
// imagenes dibuja Windows y (lo cuenta T500VenusMft.dll) quien descodifica.  Todo va a medida.txt.  Como administrador.
#include <windows.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <tlhelp32.h>
#include <algorithm>
#include <cstdio>
#include <map>
#include <string>
#include <vector>

struct Pr { std::wstring n; ULONGLONG t; };
static std::map<DWORD, Pr> Foto()
{
    std::map<DWORD, Pr> r; PROCESSENTRY32W e = { sizeof(e) };
    HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    for (BOOL b = Process32FirstW(s, &e); b; b = Process32NextW(s, &e)) {
        HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, e.th32ProcessID); FILETIME a, z, k, u;
        if (!h) continue;
        if (GetProcessTimes(h, &a, &z, &k, &u)) r[e.th32ProcessID] = { e.szExeFile, (((ULONGLONG)k.dwHighDateTime + u.dwHighDateTime) << 32) + k.dwLowDateTime + u.dwLowDateTime };
        CloseHandle(h);
    }
    CloseHandle(s);
    return r;
}

static void Notas(DWORD v) { RegSetKeyValueW(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Services\\T500Venus\\Parameters", L"Notas", REG_DWORD, &v, sizeof(v)); }

int wmain(int c, wchar_t **v)
{
    wchar_t ruta[MAX_PATH], log[MAX_PATH]; long ini = 0; FILE *l, *f; std::vector<std::string> lin; SYSTEMTIME t; char b[600];
    if (c < 2) { puts("medir-video video.mp4 [segundos]"); return 1; }
    int seg = c > 2 ? _wtoi(v[2]) : 35;
    GetFullPathNameW(v[1], MAX_PATH, ruta, nullptr);
    GetWindowsDirectoryW(log, MAX_PATH - 20); wcscat(log, L"\\T500Venus.log");
    if ((l = _wfopen(log, L"rb")) != nullptr) { fseek(l, 0, SEEK_END); ini = ftell(l); fclose(l); }
    Notas(1);
    printf("Se abre el video: no toques nada durante %d segundos.\n", seg);
    auto a = Foto(); LARGE_INTEGER q0, q1, fr; QueryPerformanceFrequency(&fr); QueryPerformanceCounter(&q0);
    DWM_TIMING_INFO d0 = { sizeof(d0) }, d1 = { sizeof(d1) };
    HRESULT hd = DwmGetCompositionTimingInfo(nullptr, &d0);
    ShellExecuteW(nullptr, L"open", ruta, nullptr, nullptr, SW_SHOWMAXIMIZED);
    for (int i = 0; i < seg; i++) {
        Sleep(1000);
        auto z = Foto(); QueryPerformanceCounter(&q1); d1.cbSize = sizeof(d1); hd = DwmGetCompositionTimingInfo(nullptr, &d1);
        double s = (double)(q1.QuadPart - q0.QuadPart) / fr.QuadPart, total = 0; std::map<std::wstring, double> g;
        for (auto &p : z) { auto x = a.find(p.first); double k = (p.second.t - (x != a.end() && x->second.t <= p.second.t ? x->second.t : 0)) / 1e7 / s * 100; g[p.second.n] += k; total += k; }
        std::vector<std::pair<double, std::wstring>> o; for (auto &p : g) o.push_back({ p.second, p.first });
        std::sort(o.rbegin(), o.rend());
        GetLocalTime(&t);
        int n = snprintf(b, sizeof(b), "%02d:%02d:%02d   CPU %3.0f %% de 800;", t.wHour, t.wMinute, t.wSecond, total);
        for (size_t k = 0; k < o.size() && k < 5 && o[k].first >= 3; k++) n += snprintf(b + n, sizeof(b) - n, " %ls %.0f", o[k].second.c_str(), o[k].first);
        if (SUCCEEDED(hd)) snprintf(b + n, sizeof(b) - n, "; Windows dibuja %.0f imagenes por segundo", (double)(d1.cFrame - d0.cFrame) / s);
        lin.push_back(b); puts(b);
        a = z; q0 = q1; d0 = d1;
    }
    Notas(0);
    f = _wfopen(L"medida.txt", L"w");
    if (!f) { puts("No puedo escribir medida.txt"); return 1; }
    if ((l = _wfopen(log, L"rb")) != nullptr) {
        fseek(l, 0, SEEK_END); if (ftell(l) < ini) ini = 0;
        fseek(l, ini, SEEK_SET);
        while (fgets(b, sizeof(b), l)) { b[strcspn(b, "\r\n")] = 0; lin.push_back(b); }
        fclose(l);
    }
    std::stable_sort(lin.begin(), lin.end(), [](const std::string &x, const std::string &y) { return x.compare(0, 8, y, 0, 8) < 0; });
    fprintf(f, "Pantalla %dx%d\n", GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN));
    for (auto &x : lin) fprintf(f, "%s\n", x.c_str());
    fclose(f);
    puts("\nGuardado en medida.txt");
    return 0;
}
