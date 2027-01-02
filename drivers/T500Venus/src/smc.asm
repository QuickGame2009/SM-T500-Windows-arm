; T500Smc(ULONG64 r[8]) - llamada a TrustZone (SMC) con r[0..7] en x0..x7.  Al volver deja x0..x3 y x6 en r[].
; x18 no se toca; el resto de registros que TrustZone puede cambiar (x4-x17) ya son volatiles para el compilador.
    AREA |.text|, CODE, READONLY, ALIGN=2
    EXPORT T500Smc
T500Smc PROC
    stp     x19, x30, [sp, #-16]!
    mov     x19, x0
    ldp     x2, x3, [x19, #16]
    ldp     x4, x5, [x19, #32]
    ldp     x6, x7, [x19, #48]
    ldp     x0, x1, [x19]
    smc     #0
    stp     x0, x1, [x19]
    stp     x2, x3, [x19, #16]
    str     x6, [x19, #48]
    ldp     x19, x30, [sp], #16
    ret
    ENDP

; T500Limpiar(void *p, size_t n): escribe en la RAM y olvida lo que haya en la cache de [p, p+n)
    EXPORT T500Limpiar
T500Limpiar PROC
    add     x1, x0, x1
    bic     x0, x0, #63
otra
    dc      civac, x0
    add     x0, x0, #64
    cmp     x0, x1
    blo     otra
    dsb     sy
    ret
    ENDP
    END
