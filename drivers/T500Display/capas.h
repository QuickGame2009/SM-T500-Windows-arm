// capas.h - cuentas para colocar y girar el video, y copiar el escritorio con el hueco transparente.  Lo incluye dpu.cxx; sin nada
// del nucleo, para poder probarlo en el PC.
//
// Giro como en copia.h (1 = nada, 2 = 90, 3 = 180, 4 = 270).  90: columna = y, fila = Mh-1-x.  270: columna = Mw-1-y, fila = x.

typedef struct { LONG X, Y, An, Al; } ZONA;

static BOOLEAN DeLado(ULONG Giro) { return Giro == 2 || Giro == 4; }

// Donde cae la zona Z de una imagen sin girar en la girada, que mide Mw x Mh.
static ZONA Girada(ZONA Z, ULONG Giro, LONG Mw, LONG Mh)
{
    ZONA r = Z;
    if (Giro == 2)      { r.X = Z.Y; r.Y = Mh - Z.X - Z.An; r.An = Z.Al; r.Al = Z.An; }
    else if (Giro == 4) { r.X = Mw - Z.Y - Z.Al; r.Y = Z.X; r.An = Z.Al; r.Al = Z.An; }
    else if (Giro == 3) { r.X = Mw - Z.X - Z.An; r.Y = Mh - Z.Y - Z.Al; }
    return r;
}

typedef struct { ULONG Sx, Sy, Sw, Sh, Dx, Dy, Dw, Dh; } CAPA;     // que trozo lee la capa y donde lo pone

static LONG Redondo(LONG64 V, LONG Mul, LONG Div) { V = 2 * V * Mul + Div; Div *= 2; return (LONG)(V >= 0 ? V / Div : -((-V + Div - 1) / Div)); }

// V: donde quiere el programa el video, en puntos del escritorio (EscAn x EscAl).  La imagen ya girada mide W x H.  Espejo: la capa se
// invierte por hardware (bit 0 a lo ancho, bit 1 a lo alto) porque el panel esta montado al reves; el sitio hay que darlo invertido.
// FALSE: no se ve nada o es mas pequeno (o mas grande) de lo que puede el escalador.
static BOOLEAN Colocar(CAPA* C, ZONA V, ULONG Giro, LONG EscAn, LONG EscAl, LONG PanAn, LONG PanAl, LONG W, LONG H, ULONG Espejo)
{
    const LONG lw = DeLado(Giro) ? PanAl : PanAn, lh = DeLado(Giro) ? PanAn : PanAl;
    ZONA z;
    LONG x0, y0, x1, y1, sx0, sy0, sx1, sy1;
    if (V.An <= 0 || V.Al <= 0 || EscAn <= 0 || EscAl <= 0 || V.An > 32000 || V.Al > 32000 || V.X < -32000 || V.X > 32000 || V.Y < -32000 || V.Y > 32000) return FALSE;
    z.X = Redondo(V.X, lw, EscAn); z.An = Redondo((LONG64)V.X + V.An, lw, EscAn) - z.X;
    z.Y = Redondo(V.Y, lh, EscAl); z.Al = Redondo((LONG64)V.Y + V.Al, lh, EscAl) - z.Y;
    if (z.An <= 0 || z.Al <= 0) return FALSE;
    z = Girada(z, Giro, PanAn, PanAl);
    x0 = max(z.X, 0); y0 = max(z.Y, 0); x1 = min(z.X + z.An, PanAn); y1 = min(z.Y + z.Al, PanAl);
    if (x1 - x0 < 16 || y1 - y0 < 16) return FALSE;
    sx0 = (LONG)((LONG64)(x0 - z.X) * W / z.An) & ~1; sx1 = min((LONG)(((LONG64)(x1 - z.X) * W + z.An - 1) / z.An + 1) & ~1, W);
    sy0 = (LONG)((LONG64)(y0 - z.Y) * H / z.Al) & ~1; sy1 = min((LONG)(((LONG64)(y1 - z.Y) * H + z.Al - 1) / z.Al + 1) & ~1, H);
    C->Sx = sx0; C->Sy = sy0; C->Sw = sx1 - sx0; C->Sh = sy1 - sy0;
    C->Dw = x1 - x0; C->Dh = y1 - y0;
    C->Dx = Espejo & 1 ? PanAn - x1 : x0;
    C->Dy = Espejo & 2 ? PanAl - y1 : y0;
    if (sx1 - sx0 < 16 || sy1 - sy0 < 16) return FALSE;
    return C->Sw <= 4 * C->Dw && C->Sh <= 4 * C->Dh && C->Dw <= 20 * C->Sw && C->Dh <= 20 * C->Sh;
}

// Los 17 numeros de la conversion de color, listos para los registros (dpu_hw_csc_setup de Linux): 9 coeficientes (S4.9), 3 restas y 3 topes.
static VOID Colores(ULONG R[17], BOOLEAN Bt601, BOOLEAN Completo)
{
    // Y, y lo que aportan Cr al rojo, Cb y Cr al verde y Cb al azul; en 1/512
    static const LONG c[2][2][5] = { { { 596, 918, -109, -273, 1082 }, { 512, 806, -96, -240, 950 } }, { { 596, 817, -201, -416, 1033 }, { 512, 718, -176, -366, 907 } } };
    const LONG* k = c[Bt601 ? 1 : 0][Completo ? 1 : 0];
    const LONG m[9] = { k[0], 0, k[1], k[0], k[2], k[3], k[0], k[4], 0 };
    for (ULONG i = 0; i < 4; i++) R[i] = ((ULONG)m[2 * i] & 0x1FFF) | (((ULONG)m[2 * i + 1] & 0x1FFF) << 16);
    R[4] = (ULONG)m[8] & 0x1FFF;
    R[5] = Completo ? 0x000003FF : (0x40u << 16) | 0x3AC;           // topes de entrada, en 10 bits
    R[6] = R[7] = Completo ? 0x000003FF : (0x40u << 16) | 0x3C0;
    R[8] = R[9] = R[10] = 0x3FF;                                    // y de salida
    R[11] = Completo ? 0 : 0xFFC0;                                  // -64
    R[12] = R[13] = 0xFE00;                                         // -512
    R[14] = R[15] = R[16] = 0;
}

// Gira un plano (E bytes por punto, 1 o 2) de W x H puntos.  Por bloques de 32 filas: cada escritura son bytes seguidos.
static VOID GirarPlano(PUCHAR D, LONG PasoD, const UCHAR* S, LONG PasoS, LONG W, LONG H, ULONG E, ULONG Giro)
{
    if (DeLado(Giro)) {
        for (LONG y = 0; y < H; y += 32) {
            const LONG n = min(32, H - y);
            const UCHAR* s = S + (LONG64)(Giro == 4 ? y + n - 1 : y) * PasoS;
            const LONG ps = Giro == 4 ? -PasoS : PasoS, pd = Giro == 4 ? PasoD : -PasoD;
            PUCHAR d = Giro == 4 ? D + (LONG64)(H - y - n) * E : D + (LONG64)(W - 1) * PasoD + (LONG64)y * E;
            for (LONG x = 0; x < W; x++, d += pd) {
                ULONG64 t[8];
                if (E == 1) for (LONG k = 0; k < n; k++) ((PUCHAR)t)[k] = s[(LONG64)k * ps + x];
                else        for (LONG k = 0; k < n; k++) ((USHORT*)t)[k] = *(const USHORT*)(s + (LONG64)k * ps + 2 * x);
                RtlCopyMemory(d, t, n * E);
            }
        }
    } else for (LONG y = 0; y < H; y++) {
        const UCHAR* s = S + (LONG64)y * PasoS;
        PUCHAR d = D + (LONG64)(Giro == 3 ? H - 1 - y : y) * PasoD;
        if (Giro != 3) RtlCopyMemory(d, s, W * E);
        else if (E == 1) for (LONG x = 0; x < W; x++) d[W - 1 - x] = s[x];
        else for (LONG x = 0; x < W; x++) ((USHORT*)d)[W - 1 - x] = ((const USHORT*)s)[x];
    }
}

#define CLAVE T500VIDEO_CLAVE

// Copia la zona R poniendo opacos todos los puntos menos los del color clave, que quedan a cero (transparentes).
static VOID CopiarAlfa(PUCHAR Dst, LONG PasoD, const UCHAR* Src, LONG PasoS, const RECT* R)
{
    const uint32x4_t rgb = vdupq_n_u32(0xFFFFFF), opaco = vdupq_n_u32(0xFF000000), clave = vdupq_n_u32(CLAVE);
    for (LONG y = R->top; y < R->bottom; y++) {
        const ULONG32* s = (const ULONG32*)(Src + (LONG64)y * PasoS);
        ULONG32* d = (ULONG32*)(Dst + (LONG64)y * PasoD);
        LONG x = R->left;
        for (; x + 4 <= R->right; x += 4) {
            const uint32x4_t p = vld1q_u32(s + x);
            vst1q_u32(d + x, vbicq_u32(vorrq_u32(p, opaco), vceqq_u32(vandq_u32(p, rgb), clave)));
        }
        for (; x < R->right; x++) d[x] = (s[x] & 0xFFFFFF) == CLAVE ? 0 : s[x] | 0xFF000000;
    }
}

// Que zona del destino (Dw x Dh) cambia si cambia R en el origen (Sw x Sh): un punto mas por cada lado, que se mezcla con sus vecinos.
static RECT Ampliada(const RECT* R, LONG Sw, LONG Sh, LONG Dw, LONG Dh)
{
    RECT d;
    d.left = max((LONG)((LONG64)(R->left - 1) * Dw / Sw) - 1, 0); d.right = min((LONG)(((LONG64)(R->right + 1) * Dw + Sw - 1) / Sw) + 1, Dw);
    d.top = max((LONG)((LONG64)(R->top - 1) * Dh / Sh) - 1, 0);   d.bottom = min((LONG)(((LONG64)(R->bottom + 1) * Dh + Sh - 1) / Sh) + 1, Dh);
    return d;
}

// Pinta la zona R del destino (Dw x Dh) ampliando el origen (Sw x Sh), con la clave transparente.  Mezcla los cuatro vecinos.
static VOID AmpliarAlfa(PUCHAR Dst, LONG PasoD, LONG Dw, LONG Dh, const UCHAR* Src, LONG PasoS, LONG Sw, LONG Sh, const RECT* R)
{
    const ULONG px = (ULONG)(((ULONG64)Sw << 16) / Dw), py = (ULONG)(((ULONG64)Sh << 16) / Dh);
    const uint32x4_t rgb = vdupq_n_u32(0xFFFFFF), opaco = vdupq_n_u32(0xFF000000), clave = vdupq_n_u32(CLAVE);
    for (LONG y = R->top; y < R->bottom; y++) {
        const LONG vy = (LONG)min((LONG64)max((LONG64)y * py + (LONG64)(py >> 1) - 0x8000, 0), ((LONG64)Sh - 1) << 16), y0 = vy >> 16, y1 = min(y0 + 1, Sh - 1);
        const ULONG32 *a = (const ULONG32*)(Src + (LONG64)y0 * PasoS), *b = (const ULONG32*)(Src + (LONG64)y1 * PasoS);
        const USHORT fy = (USHORT)((vy >> 8) & 0xFF);
        ULONG32* d = (ULONG32*)(Dst + (LONG64)y * PasoD);
        for (LONG x = R->left; x < R->right; x++) {
            const LONG vx = (LONG)min((LONG64)max((LONG64)x * px + (LONG64)(px >> 1) - 0x8000, 0), ((LONG64)Sw - 1) << 16), x0 = vx >> 16, x1 = min(x0 + 1, Sw - 1);
            const USHORT fx = (USHORT)((vx >> 8) & 0xFF);
            const ULONG32 cuatro[4] = { a[x0], a[x1], b[x0], b[x1] };
            uint32x4_t p = vld1q_u32(cuatro);
            p = vbicq_u32(vorrq_u32(p, opaco), vceqq_u32(vandq_u32(p, rgb), clave));
            const uint8x16_t q = vreinterpretq_u8_u32(p);
            // filas: (a*(256-fy) + b*fy) / 256; luego columnas
            const uint16x8_t f = vshrq_n_u16(vmlaq_n_u16(vmulq_n_u16(vmovl_u8(vget_low_u8(q)), (USHORT)(256 - fy)), vmovl_u8(vget_high_u8(q)), fy), 8);
            const uint16x4_t c = vshr_n_u16(vmla_n_u16(vmul_n_u16(vget_low_u16(f), (USHORT)(256 - fx)), vget_high_u16(f), fx), 8);
            vst1_lane_u32(d + x, vreinterpret_u32_u8(vmovn_u16(vcombine_u16(c, c))), 0);
        }
    }
}
