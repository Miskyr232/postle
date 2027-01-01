#include <inttypes.h>

#pragma once

#define TYPE_LIST                                                                                  \
    X(NUL,   "nul",   "",            "",        -1, -1)                                                                      \
    X(I8,    "i8",    "int8_t",      "%d",       0,  0)                                                                 \
    X(I16,   "i16",   "int16_t",     "%hd",      0,  1)                                                             \
    X(I32,   "i32",   "int32_t",     "%d",       1,  2)                                                              \
    X(I64,   "i64",   "int64_t",     "%" PRId64, 2,  3)                                                            \
    X(U8,    "u8",    "uint8_t",     "%u",       0,  0)                                                                 \
    X(U16,   "u16",   "uint16_t",    "%u",       0,  1)                                                             \
    X(U32,   "u32",   "uint32_t",    "%u",       1,  2)                                                              \
    X(U64,   "u64",   "uint64_t",    "%" PRIu64, 2,  3)                                                            \
    X(F32,   "f32",   "float",       "%f",       3,  4)                                                                \
    X(F64,   "f64",   "double",      "%f",       4,  5)                                                               \
    X(STRING,"str",   "const char*", "%s",      -1, -1)                                                      \
    X(BOOL,  "bool",  "char",        "%d",      -1, -1)                                                              \
    X(BLOCK, "block", "char",        "%d",      -1, -1)

typedef enum {
    TYPE_NONE,
#define X(id, name, c, fmt, rank, coRank) id,
    TYPE_LIST
#undef X
        TYPE_COUNT
} Type;

const char* typeToC(Type t);
const char* typeToFmt(Type t);
int typeRank(Type t);
Type promote(Type l, Type r);
const char* typeToStr(Type t);
int typeToCo(Type t);
