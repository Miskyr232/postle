#include "compiler.h"
#include <stdio.h>

int main(int argc, char** argv) {
    if (argc < 2)
        printf("Use: forge filename.pl out\n");
    else if (argc < 3)
        compile_file(argv[1], "out");
    else if(argc == 3)
        compile_file(argv[1], argv[2]);
    return 0;
}
