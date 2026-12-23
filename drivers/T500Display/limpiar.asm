; T500Limpiar(void *p, size_t n): escribe en la RAM lo que haya en la cache de [p, p+n).  Quien la llama pone el dsb.
    AREA |.text|, CODE, READONLY, ALIGN=2
    EXPORT T500Limpiar
T500Limpiar PROC
    cbz     x1, fin
    add     x1, x0, x1
    bic     x0, x0, #63
otra
    dc      cvac, x0
    add     x0, x0, #64
    cmp     x0, x1
    blo     otra
fin
    ret
    ENDP

; T500Olvidar: lo mismo y ademas se olvida de ello, para leer luego lo que haya escrito otro chip.
    EXPORT T500Olvidar
T500Olvidar PROC
    cbz     x1, fin2
    add     x1, x0, x1
    bic     x0, x0, #63
otra2
    dc      civac, x0
    add     x0, x0, #64
    cmp     x0, x1
    blo     otra2
    dsb     sy
fin2
    ret
    ENDP
    END
