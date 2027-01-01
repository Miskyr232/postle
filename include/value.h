#pragma once

#include "tokens.h"
#include "types.h"
#include <stdbool.h>

typedef enum { VAL_EXPR, VAL_TYPE, VAL_IDENT, VAL_BLOCK } ValueKind;

typedef struct {
    Type type;
} TypeValue;

typedef struct {
    Type type;
    char* expr;
    bool is_literal;
} ExprValue;

typedef struct {
    char* name;
} IdentValue;

typedef struct {
    int start;
    int len;
} BlockValue;

typedef struct {
    union {
        ExprValue expr;
        BlockValue block;
        TypeValue type;
        IdentValue ident;
    } as;
    ValueKind kind;
} Value;

bool value_equal(Value a, Value b);
