#include "compiler.h"
#include <stdio.h>

int main(int argc, char** argv) {
    if (argc < 2)
        printf("Use: forge filename.fr");
    compile_file(argv[1], "out.c");
    return 0;
}
