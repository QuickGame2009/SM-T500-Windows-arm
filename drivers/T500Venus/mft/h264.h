// h264.h - leer lo justo de un H.264 (Annex B): sus trozos (NAL) y la cabecera de la secuencia (SPS).
#pragma once
#include <vector>
#include <cstdint>
#include <cstddef>

struct Sps { unsigned an = 0, al = 0, codAn = 0, codAl = 0, refs = 0, nivel = 0, perfil = 0; bool vale = false; };   // vale: Venus puede con el

class Bits {
    const std::vector<uint8_t> &d; size_t p = 0;
public:
    bool mal = false;
    explicit Bits(const std::vector<uint8_t> &v) : d(v) {}
    unsigned u(unsigned n) { unsigned v = 0; while (n--) { if (p >= d.size() * 8) { mal = true; return 0; } v = v << 1 | (d[p >> 3] >> (7 - (p & 7)) & 1); p++; } return v; }
    unsigned ue() { unsigned z = 0; while (!u(1)) if (mal || ++z > 31) { mal = true; return 0; } return (1u << z) - 1 + u(z); }
    int se() { unsigned k = ue(); return k & 1 ? int((k + 1) / 2) : -int(k / 2); }
};

// Llama a f(tipo, inicio, fin) por cada NAL; inicio apunta al 00 00 01
template <class F> void CadaNal(const uint8_t *d, size_t n, F f)
{
    size_t ini = n;
    for (size_t i = 0; i + 3 <= n; ) {
        if (d[i + 2] > 1) { i += 3; continue; }
        if (d[i] == 0 && d[i + 1] == 0 && d[i + 2] == 1) {
            if (ini < n && ini + 3 < i) f(d[ini + 3] & 31, d + ini, d + i);
            ini = i; i += 3;
        } else i++;
    }
    if (ini < n && ini + 3 < n) f(d[ini + 3] & 31, d + ini, d + n);
}

inline Sps LeeSps(const uint8_t *a, const uint8_t *b)       // sin el 00 00 01
{
    std::vector<uint8_t> r; Sps s;
    for (const uint8_t *q = a + 1; q < b; q++) {            // quitar los 03 de relleno
        if (q >= a + 3 && *q == 3 && q[-1] == 0 && q[-2] == 0) continue;
        r.push_back(*q);
    }
    Bits t(r);
    unsigned croma = 1, prof = 8, marcos, x1 = 0, x2 = 0, y1 = 0, y2 = 0; bool sep = false;
    s.perfil = t.u(8); t.u(8); s.nivel = t.u(8); t.ue();
    switch (s.perfil) {
    case 100: case 110: case 122: case 244: case 44: case 83: case 86: case 118: case 128: case 138: case 139: case 134: case 135:
        croma = t.ue(); if (croma == 3) sep = t.u(1);
        { unsigned l = t.ue(), c = t.ue(); prof = 8 + (l > c ? l : c); }
        t.u(1);
        if (t.u(1)) for (int i = 0; i < (croma == 3 ? 12 : 8); i++) if (t.u(1)) {
            int ult = 8, sig = 8;
            for (int j = 0; j < (i < 6 ? 16 : 64) && !t.mal; j++) { if (sig) sig = (ult + t.se() + 256) % 256; ult = sig ? sig : ult; }
        }
    }
    t.ue();
    { unsigned poc = t.ue(); if (poc == 0) t.ue(); else if (poc == 1) { t.u(1); t.se(); t.se(); unsigned k = t.ue(); while (k-- && !t.mal) t.se(); } }
    s.refs = t.ue(); t.u(1);
    { unsigned w = t.ue() + 1, h = t.ue() + 1; marcos = t.u(1); if (w > 512 || h > 512) return s; s.codAn = 16 * w; s.codAl = 16 * h * (2 - marcos); }
    if (!marcos) t.u(1);
    t.u(1);
    if (t.u(1)) { x1 = t.ue(); x2 = t.ue(); y1 = t.ue(); y2 = t.ue(); }
    if (t.mal || x1 > 512 || x2 > 512 || y1 > 512 || y2 > 512) return s;
    s.an = s.codAn - 2 * (x1 + x2); s.al = s.codAl - 2 * (2 - marcos) * (y1 + y2);
    s.vale = croma == 1 && !sep && prof == 8 && marcos && !x1 && !y1 && s.an <= s.codAn && s.al <= s.codAl && s.an >= 128 && s.al >= 128 &&
             s.codAn <= 1920 && s.codAl <= 1920 && s.codAn / 16 * (s.codAl / 16) <= 8160;
    return s;
}
