// hevc.h - leer lo justo de un HEVC (Annex B): el tamano y si Venus puede con el (perfil principal, 8 bits).
#pragma once
#include "h264.h"

inline Sps LeeSpsHevc(const uint8_t *a, const uint8_t *b)   // sin el 00 00 01; el NAL 33
{
    std::vector<uint8_t> r; Sps s;
    for (const uint8_t *q = a + 2; q < b; q++) { if (q >= a + 4 && *q == 3 && q[-1] == 0 && q[-2] == 0) continue; r.push_back(*q); }
    Bits t(r);
    unsigned capas, croma, l, c, x1 = 0, x2 = 0, y1 = 0, y2 = 0, hay[8] = {}, niv[8] = {};
    auto salta = [&](unsigned n) { while (n > 16) { t.u(16); n -= 16; } t.u(n); };
    t.u(4); capas = t.u(3); t.u(1);
    t.u(3); s.perfil = t.u(5); salta(80); s.nivel = t.u(8);
    for (unsigned i = 0; i < capas; i++) { hay[i] = t.u(1); niv[i] = t.u(1); }
    if (capas) for (unsigned i = capas; i < 8; i++) t.u(2);
    for (unsigned i = 0; i < capas; i++) { if (hay[i]) salta(88); if (niv[i]) t.u(8); }
    t.ue(); croma = t.ue(); if (croma == 3) t.u(1);
    s.codAn = t.ue(); s.codAl = t.ue();
    if (t.u(1)) { x1 = t.ue(); x2 = t.ue(); y1 = t.ue(); y2 = t.ue(); }
    l = t.ue(); c = t.ue();
    if (t.mal || s.codAn > 8192 || s.codAl > 8192 || x1 > 512 || x2 > 512 || y1 > 512 || y2 > 512) return Sps();
    s.an = s.codAn - 2 * (x1 + x2); s.al = s.codAl - 2 * (y1 + y2);
    s.vale = croma == 1 && !l && !c && !x1 && !y1 && s.an <= s.codAn && s.al <= s.codAl && s.an >= 128 && s.al >= 128 && s.codAn <= 1920 && s.codAl <= 1920 && (s.codAn + 15) / 16 * ((s.codAl + 15) / 16) <= 8160;
    return s;
}
inline Sps SpsHevcDe(const uint8_t *d, size_t n) { Sps s; CadaNal(d, n, [&](int, const uint8_t *a, const uint8_t *b) { if ((a[3] >> 1 & 63) == 33 && !s.codAn) s = LeeSpsHevc(a + 3, b); }); return s; }

// VP9: solo el perfil 0 (8 bits, 4:2:0)
inline bool Vp9Vale(const uint8_t *d, size_t n) { return n && d[0] >> 6 == 2 && !(d[0] & 0x30); }
