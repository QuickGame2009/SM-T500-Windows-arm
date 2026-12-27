// cosas.c - lo de fuera de prueba.cpp, que usa las cabeceras del nucleo
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
static FILE *f;
int Lee(void *d, unsigned long n) { return !n || fread(d, n, 1, f) == 1; }
void Di(const char *t, ...) { va_list a; va_start(a, t); vprintf(t, a); va_end(a); }
void *Pide(size_t n) { return calloc(1, n); }
void Suelta(void *p) { free(p); }
int Probar(void);
int main(int n, char **a) { f = n > 1 ? fopen(a[1], "rb") : NULL; return f ? Probar() : 2; }
