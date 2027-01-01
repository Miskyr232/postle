#include "compiler.h"
#include "stb_ds.h"

#ifdef DEBUG
static void dump_stack(BodyCompiler* comp, Token token) {
    fprintf(stderr, "line %d, token '%.*s' | stack:", (int)token.line, (int)token.len, token.start);

    for (int i = 0; i < arrlen(comp->stack); i++) {
        Value v = comp->stack[i];
        switch (v.kind) {
        case VAL_EXPR:
            fprintf(stderr, " [expr %s : %s]", v.as.expr.expr, typeToStr(v.as.expr.type));
            break;
        case VAL_IDENT: fprintf(stderr, " [ident %s]", v.as.ident.name); break;
        case VAL_TYPE:  fprintf(stderr, " [type %s]", typeToStr(v.as.type.type)); break;
        case VAL_BLOCK: fprintf(stderr, " [block %d+%d]", v.as.block.start, v.as.block.len); break;
        }
    }
    fputc('\n', stderr);
}
#define DUMP(comp, token) dump_stack(comp, token)
#else
#define DUMP(comp, token) ((void)0)
#endif
