/* funciones de POSIX que Windows no tiene y que freedreno solo usa para depurar */
#pragma once
#ifndef __ASSEMBLER__
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef __cplusplus
extern "C" {
#endif
FILE *open_memstream(char **p, size_t *n);
FILE *fmemopen(void *b, size_t n, const char *m);
long long getline(char **l, size_t *n, FILE *f);
#ifdef __cplusplus
}
#endif
#ifndef O_CLOEXEC
#define O_CLOEXEC 0
#endif
#endif
#ifndef _SC_NPROCESSORS_ONLN
#define _SC_NPROCESSORS_ONLN 1
#define sysconf(x) ((long)atoi(getenv("NUMBER_OF_PROCESSORS") ? getenv("NUMBER_OF_PROCESSORS") : "4"))
#endif
