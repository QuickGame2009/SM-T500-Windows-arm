// copia.h - copia de una zona de la imagen de Windows a la del panel, girandola si hace falta.  Lo incluye dpu.cxx.
//
// R en coordenadas de la imagen de origen.  90: columna = y, fila = Mh-1-x.  270: columna = Mw-1-y, fila = x.
// Mw x Mh: tamano del modo sin girar.  Sw x Sh: lo que mide el origen; nunca se lee fuera.
// Girando se va por bloques de 16 filas de origen: cada escritura son 64 bytes seguidos, lo que agrupa la memoria de destino.
// Dos trozos con filas distintas (de 16 en 16) escriben en columnas distintas: se pueden copiar a la vez desde varios nucleos.

// 16 filas (F[0..15]) y las columnas X0..X1 (multiplo de 4) a X1-X0 filas de 16 puntos.
static VOID Bloque16(PUCHAR D, LONG64 PasoD, const UCHAR* const* F, LONG X0, LONG X1)
{
    for (LONG x = X0; x < X1; x += 4) {
        uint32x4_t s[4][4];
        if (!(x & 15)) for (LONG k = 0; k < 16; k++) __prefetch(F[k] + (LONG64)x * 4 + 256);
        for (LONG q = 0; q < 4; q++) {
            uint32x4_t a = vld1q_u32((const ULONG32*)F[q * 4] + x), b = vld1q_u32((const ULONG32*)F[q * 4 + 1] + x);
            uint32x4_t c = vld1q_u32((const ULONG32*)F[q * 4 + 2] + x), d = vld1q_u32((const ULONG32*)F[q * 4 + 3] + x);
            uint32x4x2_t ab = vtrnq_u32(a, b), cd = vtrnq_u32(c, d);
            s[0][q] = vcombine_u32(vget_low_u32(ab.val[0]), vget_low_u32(cd.val[0]));
            s[1][q] = vcombine_u32(vget_low_u32(ab.val[1]), vget_low_u32(cd.val[1]));
            s[2][q] = vcombine_u32(vget_high_u32(ab.val[0]), vget_high_u32(cd.val[0]));
            s[3][q] = vcombine_u32(vget_high_u32(ab.val[1]), vget_high_u32(cd.val[1]));
        }
        for (LONG j = 0; j < 4; j++, D += PasoD)
            for (LONG q = 0; q < 4; q++) vst1q_u32((ULONG32*)D + q * 4, s[j][q]);
    }
}

// Forma: 0 = punto a punto; 1 = NEON de 16 en 16 filas; 2 = NEON de 64 en 64 (escrituras de 256 bytes seguidos).
static VOID Copiar(ULONG Forma, PUCHAR Dst, LONG PasoD, const UCHAR* Src, LONG Paso, const RECT* R, ULONG Giro, LONG Sw, LONG Sh, LONG Mw, LONG Mh)
{
    LONG x0 = max(R->left, 0), y0 = max(R->top, 0), x1 = min(R->right, Sw), y1 = min(R->bottom, Sh);
    if (x0 >= x1 || y0 >= y1) return;
    if (Giro == D3DKMDT_VPPR_ROTATE90 || Giro == D3DKMDT_VPPR_ROTATE270) {
        const BOOLEAN g270 = Giro == D3DKMDT_VPPR_ROTATE270;
        const LONG64 paso = g270 ? PasoD : -(LONG64)PasoD;
        LONG y = y0;
        if (Forma == 2 && !(y & 15)) {
            for (; y + 64 <= y1; y += 64) {
                const UCHAR* f[4][16];
                LONG xf = x0 + ((x1 - x0) & ~3);
                PUCHAR d = g270 ? Dst + (LONG64)x0 * PasoD + (LONG64)(Mw - y - 64) * 4 : Dst + (LONG64)(Mh - 1 - x0) * PasoD + (LONG64)y * 4;
                for (LONG k = 0; k < 64; k++) f[k >> 4][k & 15] = Src + (LONG64)(g270 ? y + 63 - k : y + k) * Paso;
                for (LONG x = x0; x < xf; x += 4, d += 4 * paso)
                    for (LONG b = 0; b < 4; b++) Bloque16(d + b * 64, paso, f[b], x, x + 4);
                for (LONG x = xf; x < x1; x++, d += paso)
                    for (LONG k = 0; k < 64; k++) ((ULONG32*)d)[k] = ((const ULONG32*)f[k >> 4][k & 15])[x];
            }
        }
        while (y < y1) {
            LONG yf = min((y & ~15) + 16, y1), n = yf - y, x = x0;
            const UCHAR* f[16];
            PUCHAR d = g270 ? Dst + (LONG64)x0 * PasoD + (LONG64)(Mw - yf) * 4 : Dst + (LONG64)(Mh - 1 - x0) * PasoD + (LONG64)y * 4;
            for (LONG k = 0; k < n; k++) f[k] = Src + (LONG64)(g270 ? yf - 1 - k : y + k) * Paso;
            if (n == 16 && Forma) {
                LONG xf = x0 + ((x1 - x0) & ~3);
                Bloque16(d, paso, f, x0, xf);
                d += (xf - x0) * paso;
                x = xf;
            }
            for (; x < x1; x++, d += paso)
                for (LONG k = 0; k < n; k++) ((ULONG32*)d)[k] = ((const ULONG32*)f[k])[x];
            y = yf;
        }
    } else if (Giro == D3DKMDT_VPPR_ROTATE180) {
        for (LONG y = y0; y < y1; y++) {
            const ULONG32* s = (const ULONG32*)(Src + (LONG64)y * Paso);
            ULONG32* d = (ULONG32*)(Dst + (LONG64)(Mh - 1 - y) * PasoD);
            for (LONG x = x1 - 1; x >= x0; x--) d[Mw - 1 - x] = s[x];
        }
    } else {
        for (LONG y = y0; y < y1; y++) RtlCopyMemory(Dst + (LONG64)y * PasoD + (LONG64)x0 * 4, Src + (LONG64)y * Paso + (LONG64)x0 * 4, (SIZE_T)(x1 - x0) * 4);
    }
}

static ULONG64 Area(const RECT& R) { return (R.right > R.left && R.bottom > R.top) ? (ULONG64)(R.right - R.left) * (R.bottom - R.top) : 0; }

// Junta los trozos que se pisan: al mover una ventana, lo de antes y lo de ahora son casi la misma zona y se copiaba dos veces.
// Dos trozos pasan a ser el rectangulo que los contiene si asi no se copian mas puntos.  Nunca deja nada fuera.
static ULONG Juntar(RECT* R, ULONG N)
{
    for (ULONG i = 0; i < N; ) if (Area(R[i])) i++; else R[i] = R[--N];
    for (ULONG i = 0; i < N; i++)
        for (ULONG j = i + 1; j < N; ) {
            RECT u = { min(R[i].left, R[j].left), min(R[i].top, R[j].top), max(R[i].right, R[j].right), max(R[i].bottom, R[j].bottom) };
            if (Area(u) <= Area(R[i]) + Area(R[j])) { R[i] = u; R[j] = R[--N]; j = i + 1; }
            else j++;
        }
    return N;
}

// Parte los N trozos en tiras de 64 filas (de 16 en 16) para repartirlas.  Las agranda hasta multiplos de 16 filas y 4 columnas, sin salir del origen.
static ULONG Tiras(const RECT* R, ULONG N, RECT* T, ULONG Max, LONG Sw, LONG Sh)
{
    ULONG t = 0;
    for (ULONG i = 0; i < N; i++) {
        RECT r = { max(R[i].left, 0) & ~3, max(R[i].top, 0) & ~15, min((R[i].right + 3) & ~3, Sw), min((R[i].bottom + 15) & ~15, Sh) };
        while (r.top < r.bottom && r.left < r.right) {
            T[t] = r;
            if (t + (N - i) < Max) T[t].bottom = min(r.top + 64, r.bottom);
            r.top = T[t++].bottom;
        }
    }
    return t;
}
