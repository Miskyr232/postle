#include "compile-utils.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>

void compile_error(int line, const char* fmt, ...) {
    fprintf(stderr, "Error [line %d]: ", line);

    va_list args;
    va_start(args, fmt);
    vfprintf(stderr, fmt, args);
    va_end(args);

    fprintf(stderr, "\n");
    exit(1);
}
