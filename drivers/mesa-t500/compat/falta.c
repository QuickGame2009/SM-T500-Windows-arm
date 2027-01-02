#include "falta.h"
FILE *open_memstream(char **p, size_t *n) { *p = calloc(1, 1); *n = 0; return fopen("NUL", "w"); }
FILE *fmemopen(void *b, size_t n, const char *m) { FILE *f = tmpfile(); if (f) { fwrite(b, 1, n, f); rewind(f); } return f; }
long long getline(char **l, size_t *n, FILE *f)
{
   size_t k = 0; int c;
   while ((c = fgetc(f)) != EOF) { if (k + 2 > *n) { *n = *n * 2 + 128; *l = realloc(*l, *n); } (*l)[k++] = (char)c; if (c == '\n') break; }
   if (!k) return -1;
   (*l)[k] = 0; return (long long)k;
}
