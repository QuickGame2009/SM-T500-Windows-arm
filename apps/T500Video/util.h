// util.h - piezas sueltas del reproductor, sin nada de Windows para poder probarlas en el PC: subtitulos .srt, cambiar la velocidad del
// sonido sin cambiar el tono y entender los enlaces t500video:
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

struct Sub { double a, z; std::wstring t; };

inline std::wstring Utf8(const char *p, size_t n, bool *mal = nullptr)
{
    std::wstring r;
    for (size_t i = 0; i < n; ) {
        unsigned c = (unsigned char)p[i++], k = c < 0x80 ? 0 : (c >> 5) == 6 ? 1 : (c >> 4) == 14 ? 2 : (c >> 3) == 30 ? 3 : 9;
        if (k == 9) { if (mal) *mal = true; continue; }
        if (k) c &= 0x3F >> k;
        while (k--) { if (i >= n || ((unsigned char)p[i] >> 6) != 2) { if (mal) *mal = true; c = '?'; break; } c = c << 6 | ((unsigned char)p[i++] & 63); }
        if (c > 0xFFFF && sizeof(wchar_t) == 2) { c -= 0x10000; r += (wchar_t)(0xD800 + (c >> 10)); r += (wchar_t)(0xDC00 + (c & 1023)); }
        else r += (wchar_t)c;
    }
    return r;
}

// UTF-8, UTF-16 con marca, o lo que no sea UTF-8 valido: Latin-1 (los .srt viejos en espanol)
inline std::wstring Texto(const std::vector<char> &d)
{
    const unsigned char *u = (const unsigned char *)d.data(); size_t n = d.size(); std::wstring r; bool mal = false;
    if (n >= 2 && ((u[0] == 0xFF && u[1] == 0xFE) || (u[0] == 0xFE && u[1] == 0xFF))) {
        for (size_t i = 2; i + 1 < n; i += 2) r += (wchar_t)(u[0] == 0xFF ? u[i] | u[i + 1] << 8 : u[i] << 8 | u[i + 1]);
        return r;
    }
    size_t s = n >= 3 && u[0] == 0xEF && u[1] == 0xBB && u[2] == 0xBF ? 3 : 0;
    r = Utf8(d.data() + s, n - s, &mal);
    if (mal) { r.clear(); for (size_t i = 0; i < n; i++) r += (wchar_t)u[i]; }
    return r;
}

inline bool Tiempo(const std::wstring &s, size_t &i, double &t)      // 01:02:03,456
{
    double v[4] = { 0, 0, 0, 0 };
    while (i < s.size() && s[i] == ' ') i++;
    for (int k = 0; k < 4; k++) {
        size_t j = i;
        while (i < s.size() && s[i] >= '0' && s[i] <= '9') v[k] = v[k] * 10 + (s[i++] - '0');
        if (i == j) return false;
        if (k < 3) { if (i >= s.size() || (s[i] != ':' && s[i] != ',' && s[i] != '.')) return false; i++; }
    }
    t = v[0] * 3600 + v[1] * 60 + v[2] + v[3] / 1000;
    return true;
}

inline std::vector<Sub> LeeSrt(const std::wstring &todo)
{
    std::vector<Sub> r; std::vector<std::wstring> lin(1);
    for (wchar_t c : todo) { if (c == '\n') lin.emplace_back(); else if (c != '\r') lin.back() += c; }
    for (size_t n = 0; n < lin.size(); n++) {
        size_t f = lin[n].find(L"-->"), i = 0; Sub s;
        if (f == std::wstring::npos || !Tiempo(lin[n], i, s.a) || !Tiempo(lin[n], i = f + 3, s.z)) continue;
        for (n++; n < lin.size() && lin[n].find_first_not_of(L" \t") != std::wstring::npos; n++) {
            std::wstring q; bool marca = false;
            for (wchar_t c : lin[n]) { if (c == '<' || c == '{') marca = true; if (!marca) q += c; if (c == '>' || c == '}') marca = false; }
            if (!q.empty()) { if (!s.t.empty()) s.t += L"\n"; s.t += q; }
        }
        if (!s.t.empty() && s.z > s.a) r.push_back(s);
    }
    std::stable_sort(r.begin(), r.end(), [](const Sub &x, const Sub &y) { return x.a < y.a; });
    return r;
}

inline std::wstring SubEn(const std::vector<Sub> &v, double t)
{
    std::wstring r;
    for (auto &s : v) { if (s.a > t) break; if (t < s.z) { if (!r.empty()) r += L"\n"; r += s.t; } }
    return r;
}

// Estira o encoge el sonido (estereo, float) sin cambiar el tono: pega trozos de 30 ms buscando donde encajan mejor (WSOLA).
// Por cada n puntos que entran salen n / velocidad.
class Estirar {
    std::vector<float> m_e, m_cola; double m_pos = 0, m_v = 1; int m_m = 720, m_b = 480;
public:
    void Poner(double v, int hz) { m_e.clear(); m_cola.clear(); m_pos = 0; m_v = v; m_m = hz * 15 / 1000; m_b = hz / 100; }
    void Dar(const float *p, size_t n) { m_e.insert(m_e.end(), p, p + 2 * n); }
    void Sacar(std::vector<float> &sal)
    {
        if (m_v == 1) { sal.insert(sal.end(), m_e.begin(), m_e.end()); m_e.clear(); return; }
        if (m_cola.empty()) m_cola.assign(2 * m_m, 0.f);
        while ((size_t)m_pos + m_b + 2 * m_m <= m_e.size() / 2) {
            const int c = (int)m_pos; int mejor = 0; double mv = -1e30;
            for (int d = std::max(-m_b, -c); d <= m_b; d += 4) {
                const float *a = &m_e[2 * (size_t)(c + d)]; double s = 0, q = 1e-6;
                for (int i = 0; i < 2 * m_m; i += 8) { const float x = a[i] + a[i + 1]; s += x * (m_cola[i] + m_cola[i + 1]); q += x * x; }
                s /= std::sqrt(q);
                if (s > mv) { mv = s; mejor = d; }
            }
            const float *a = &m_e[2 * (size_t)(c + mejor)];
            for (int i = 0; i < m_m; i++) { const float w = (i + .5f) / m_m; for (int k = 0; k < 2; k++) sal.push_back(m_cola[2 * i + k] * (1 - w) + a[2 * i + k] * w); }
            m_cola.assign(a + 2 * m_m, a + 4 * m_m);
            m_pos += m_m * m_v;
            const long quita = (long)m_pos - m_b;
            if (quita > 0) { const size_t q = std::min((size_t)quita, m_e.size() / 2); m_e.erase(m_e.begin(), m_e.begin() + 2 * q); m_pos -= (double)q; }
        }
    }
};

inline std::string SinPorcientos(const std::string &s)
{
    std::string r;
    auto h = [](char c) { return c >= '0' && c <= '9' ? c - '0' : (c | 32) >= 'a' && (c | 32) <= 'f' ? (c | 32) - 'a' + 10 : -1; };
    for (size_t i = 0; i < s.size(); i++) if (s[i] == '%' && i + 2 < s.size() && h(s[i + 1]) >= 0 && h(s[i + 2]) >= 0) { r += (char)(h(s[i + 1]) << 4 | h(s[i + 2])); i += 2; } else r += s[i];
    return r;
}

// t500video:abrir?url=https%3A%2F%2F...&t=30&pantalla=1    Los manda una pagina web: solo se aceptan direcciones http y https.
struct Enlace { bool vale = false; std::string url; double t = 0; bool pantalla = false; };
inline Enlace LeeEnlace(const std::string &s)
{
    Enlace e; size_t i = s.find('?');
    if (s.compare(0, 10, "t500video:") || i == std::string::npos) return e;
    for (i++; i < s.size(); ) {
        size_t f = std::min(s.find('&', i), s.size()), g = s.find('=', i);
        if (g != std::string::npos && g < f) {
            std::string k = s.substr(i, g - i), v = SinPorcientos(s.substr(g + 1, f - g - 1));
            if (k == "url") e.url = v; else if (k == "t") e.t = atof(v.c_str()); else if (k == "pantalla") e.pantalla = v == "1";
        }
        i = f + 1;
    }
    e.vale = (!e.url.compare(0, 8, "https://") || !e.url.compare(0, 7, "http://")) && e.url.size() < 4000;
    for (unsigned char c : e.url) if (c < 32 || c == '"') e.vale = false;
    if (!(e.t >= 0 && e.t < 1e6)) e.t = 0;
    return e;
}
