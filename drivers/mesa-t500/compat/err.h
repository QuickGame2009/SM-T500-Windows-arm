#pragma once
#include <stdio.h>
#define err(c, ...) do { fprintf(stderr, __VA_ARGS__); exit(c); } while (0)
#define errx err
