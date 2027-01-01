#pragma once

#include "block-parser.h"
#include "tokens.h"
#include "value.h"
#include <stdbool.h>
#include <stdio.h>

typedef struct {
    char* key;
    Type value;
} VaribleEntry;

typedef struct {
    const BlockDeclaration* decl;
    bool returned;
    const Token* tokens;
    BlockSignature* sig;
    FunctionEntry* func;    // stb sh
    VaribleEntry* varibles; // stb sh
    TokensSlice* slices;    // stb arr
    int tmp_count;

    FILE* out;
    int line;

    Value* stack;
    char* lastCond;
} BodyCompiler;

void compile_file(const char* srcPath, const char* outputPath);
