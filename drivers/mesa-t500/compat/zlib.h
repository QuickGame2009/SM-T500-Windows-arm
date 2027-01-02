#pragma once
#include <stdio.h>
typedef FILE *gzFile;
#define gzopen(n, m) fopen(n, "wb")
#define gzwrite(f, p, n) ((int)fwrite(p, 1, n, f))
#define gzclose(f) fclose(f)
#define gzflush(f, x) fflush(f)
#define gzerror(f, e) ""
#define Z_SYNC_FLUSH 0
#define Z_FINISH 0
