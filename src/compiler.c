#define _POSIX_C_SOURCE 200809L
#include <stddef.h>
#include "compiler.h"
#include "block-parser.h"
#include "code-output.h"
#include "compile-utils.h"
#include "compiler-debug.h"
#include "lexer.h"
#include "stb_ds.h"
#include "tokens.h"
#include "types.h"
#include "value.h"
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <sys/wait.h>
#include <unistd.h>

static int run_cc(const char* c_path, const char* bin_path) {
    pid_t pid = fork();
    if (pid < 0) {
        perror("fork");
        return 1;
    }
    if (pid == 0) {
        execl("/bin/sh", "sh", "-c", "exec ${CC:-cc} -O2 -o \"$1\" \"$2\"", "sh", bin_path, c_path,
              (char*)NULL);
        perror("exec");
        _exit(127);
    }
    int status;
    if (waitpid(pid, &status, 0) < 0) {
        perror("waitpid");
        return 1;
    }
    return WIFEXITED(status) ? WEXITSTATUS(status) : 1;
}

static char** strings;

static char* strf(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(NULL, 0, fmt, ap);
    va_end(ap);

    char* s = malloc(n + 1);
    if (!s)
        abort();
    va_start(ap, fmt);
    vsnprintf(s, n + 1, fmt, ap);
    va_end(ap);

    arrput(strings, s);
    return s;
}

static void strings_free(void) {
    for (int i = 0; i < arrlen(strings); i++)
        free(strings[i]);
    arrfree(strings);
}


static void body_compiler_init(BodyCompiler* com, Token* tokens, FunctionEntry* func,
                               BlockDeclaration* decl, FILE* out);
static void body_compiler_compile(BodyCompiler* comp, int start, int len);
static void body_compiler_free(BodyCompiler* com);
static void emit_ret(BodyCompiler* comp);
static void emit_call(BodyCompiler* comp, char* name);

static void pushValue(BodyCompiler* comp, Value value) { arrput(comp->stack, value); }

static void scope_pop(BodyCompiler* comp, ptrdiff_t mark){
    while (shlen(comp->varibles) > mark)
        shdel(comp->varibles, comp->varibles[shlen(comp->varibles) - 1].key);
}

static bool is_signed_int(Type t)   { return t == I8 || t == I16 || t == I32 || t == I64; }
static bool is_unsigned_int(Type t) { return t == U8 || t == U16 || t == U32 || t == U64; }
static bool is_float_type(Type t)   { return t == F32 || t == F64; }

bool can_coerce(ExprValue from, Type to) {
    if (from.type == to)
        return true;

    int r_from = typeToCo(from.type);
    int r_to   = typeToCo(to);
    if (r_from < 0 || r_to < 0)
        return false;

    if (from.is_literal && from.type == I32 && (is_signed_int(to) || is_unsigned_int(to) || is_float_type(to)))
        return true;

    if ((is_signed_int(from.type) && is_signed_int(to)) ||
        (is_unsigned_int(from.type) && is_unsigned_int(to)) ||
        (is_float_type(from.type) && is_float_type(to))) {
        return r_from < r_to;
    }

    if (is_unsigned_int(from.type) && is_signed_int(to))
        return r_from < r_to;

    if ((is_signed_int(from.type) || is_unsigned_int(from.type)) && is_float_type(to))
        return r_from < r_to;

    return false;
}

static Value popValue(BodyCompiler* comp) {
    if (arrlen(comp->stack) == 0)
        compile_error(comp->line, "Stack underflow");
    return arrpop(comp->stack);
}

static void add_includes(FILE* f) {
    fputs("#include <stdio.h>\n", f);
    fputs("#include <stdint.h>\n", f);
    fputs("#include <inttypes.h>\n", f);
    fputs("#include <threads.h>\n", f);
    fputs("#include <time.h>\n", f);
}

static void add_dep(FILE* f) {
    fputs("void sleep_ms(int ms) {\nstruct timespec ts = {\n.tv_sec = ms / 1000,\n.tv_nsec = (ms % "
          "1000) * 1000000L\n};\nthrd_sleep(&ts, NULL);\n}\n",
          f);
}

static void add_main(FILE* f) { fputs("int main(){\n f_main();\n return 0;\n}", f); }
static void add_int_main(FILE* f) { fputs("int main(){\n return f_main(); \n}", f); }

static void write_signature(FILE* f, const BlockDeclaration* decl) {
    int outs = arrlen(decl->sig.outputs);
    int ins = arrlen(decl->sig.inputs);
    fprintf(f, "%s f_%s(", outs ? typeToC(decl->sig.outputs[0]) : "void", decl->name);
    if (ins == 0)
        fputs("void", f);
    for (int i = 0; i < ins; i++)
        fprintf(f, "%s%s a%d", i ? ", " : "", typeToC(decl->sig.inputs[i]), i);
    fputc(')', f);
}

static void compile_block(BlockDeclaration* decl, FunctionEntry* funcs, CodeOutput* output) {
    write_signature(output->prot_code, decl);
    fputs(";\n", output->prot_code);

    write_signature(output->functions_code, decl);
    fputs("{\n", output->functions_code);

    BodyCompiler comp;
    body_compiler_init(&comp, (Token*)decl->body, funcs, decl, output->functions_code);
    comp.decl = decl;
    comp.returned = false;
    body_compiler_compile(&comp, 0, arrlen(comp.tokens));
    if (!comp.returned)
        emit_ret(&comp);
    body_compiler_free(&comp);

    fputs("}\n", output->functions_code);
}

static void compile_blocks(BlockDeclaration* blocks, FunctionEntry* func, CodeOutput* output) {
    add_includes(output->includes_code);
    add_dep(output->types_code);
    if(arrlen(shget(func, "main").sig.outputs) == 0){
        add_main(output->main_code);
    }else{
        add_int_main(output->main_code);
    }
    for (int i = 0; i < arrlen(blocks); i++) {
        BlockDeclaration decl = blocks[i];
        compile_block(&decl, func, output);
    }
}

static void body_compiler_init(BodyCompiler* com, Token* tokens, FunctionEntry* func,
                        BlockDeclaration* decl, FILE* out) {
    com->func = func;
    sh_new_arena(com->varibles);
    com->out = out;
    com->stack = NULL;
    com->tmp_count = 0;
    com->tokens = tokens;
    com->lastCond = NULL;

    for (int i = 0; i < arrlen(decl->sig.inputs); i++)
        pushValue(com, (Value){.kind = VAL_EXPR,
                               .as.expr = {.type = decl->sig.inputs[i], .expr = strf("a%d", i)}});
}

static Value resolve(BodyCompiler* comp, Value v) {
    if (v.kind == VAL_EXPR)
        return v;
    if (v.kind != VAL_IDENT)
        compile_error(comp->line, "Expected a value");
    char* name = v.as.ident.name;
    int i = shgeti(comp->varibles, name);
    if (i == -1)
        compile_error(comp->line, "Undefined variable %s", v.as.ident.name);

    return (Value){
        .kind = VAL_EXPR,
        .as.expr.expr = strf("v_%s", name),
        .as.expr.type = comp->varibles[i].value,
        .as.expr.is_literal = false
    };
}

static void emit_binary(BodyCompiler* comp, char* op) {
    Value b = resolve(comp, popValue(comp));
    Value a = resolve(comp, popValue(comp));
    Value result = {.as.expr.type = promote(a.as.expr.type, b.as.expr.type),
                    .as.expr.expr = strf("(%s %s %s)", a.as.expr.expr, op, b.as.expr.expr),
                    .kind = VAL_EXPR};
    arrput(comp->stack, result);
}

static void emit_ident(BodyCompiler* comp, Token token) {
    Value v = {
        .as.ident.name = strf("%.*s", token.len, token.start),
        .kind = VAL_IDENT,
    };
    if (shgeti(comp->func, v.as.ident.name) >= 0) {
        emit_call(comp, v.as.ident.name);
    } else {
        pushValue(comp, v);
    }
}

static void emit_type(BodyCompiler* comp, Token token) {
    Value v = {
        .as.type.type = token.type,
        .kind = VAL_TYPE,
    };
    pushValue(comp, v);
}

static void emit_ret(BodyCompiler* comp) {
    bool has_out = arrlen(comp->decl->sig.outputs) != 0;
    Value v = {0};
    if (has_out) {
        v = resolve(comp, popValue(comp));
        if (v.as.expr.type != comp->decl->sig.outputs[0])
            compile_error(comp->line, "Return type mismatch");
    }
    if (arrlen(comp->stack) != 0)
        compile_error(comp->line, "%s: %td extra value(s) on stack at return",
                      comp->decl->name, arrlen(comp->stack));

    if (has_out)
        fprintf(comp->out, "return %s;\n", v.as.expr.expr);
    else
        fputs("return;\n", comp->out);
    comp->returned = true;
}

static void emit_let(BodyCompiler* comp) {
    Value type = popValue(comp);
    if (type.kind != VAL_TYPE)
        compile_error(comp->line, "'let' expects a type");

    Value name = popValue(comp);
    if (name.kind != VAL_IDENT)
        compile_error(comp->line, "'let' expects a new variable name");

    Value value = resolve(comp, popValue(comp));

    if (!can_coerce(value.as.expr, type.as.type.type))
        compile_error(comp->line, "Type mismatch for 'let %s': expected %s, got %s",
                      name.as.ident.name, typeToStr(type.as.type.type),
                      typeToStr(value.as.expr.type));
    if (shgeti(comp->varibles, name.as.ident.name) != -1)
        compile_error(comp->line, "Redefinition of variable %s", name.as.ident.name);

    fprintf(comp->out, "%s v_%s = %s;\n", typeToC(type.as.type.type), name.as.ident.name,
            value.as.expr.expr);
    shput(comp->varibles, name.as.ident.name, type.as.type.type);
}

static void emit_string(BodyCompiler* comp, Token token) {
    Value v = {.as.expr.expr = strf("\"%.*s\"", token.len, token.start),
               .kind = VAL_EXPR,
               .as.expr.type = STRING,
               .as.expr.is_literal = true
    };
    pushValue(comp, v);
}
static void emit_num(BodyCompiler* comp, Token token) {
    Value v = {.as.expr.expr = strf("%.*s", token.len, token.start),
               .kind = VAL_EXPR,
               .as.expr.type = I32,
               .as.expr.is_literal = true
    };
    pushValue(comp, v);
}
static void emit_float(BodyCompiler* comp, Token token) {
    bool is_double = token.type == F64;
    Value v = {.kind = VAL_EXPR,
               .as.expr.type = token.type,
               .as.expr.expr = is_double ? strf("%.*s", token.len, token.start)
                                         : strf("%.*sf", token.len, token.start),
                .as.expr.is_literal = true
    };
    pushValue(comp, v);
}
static void emit_print(BodyCompiler* comp) {
    Value value = resolve(comp, popValue(comp));
    fprintf(comp->out, "printf(\"%s\", %s);\n", typeToFmt(value.as.expr.type), value.as.expr.expr);
}
static void emit_println(BodyCompiler* comp) {
    Value value = resolve(comp, popValue(comp));
    fprintf(comp->out, "printf(\"%s\\n\", %s);\n", typeToFmt(value.as.expr.type),
            value.as.expr.expr);
}

static int find_matching(const Token* tokens, size_t start) {
    int depth = 0;
    for (size_t i = start + 1; i < (size_t)arrlen(tokens); i++) {
        if (tokens[i].tokType == TOKEN_LBLOCK)
            depth++;
        else if (tokens[i].tokType == TOKEN_RBLOCK) {
            if (depth == 0)
                return i;
            depth--;
        }
    }
    return -1;
}

static void emit_do(BodyCompiler* comp) {
    Value v = popValue(comp);
    if (v.kind != VAL_BLOCK)
        compile_error(comp->line, "Expected block for 'do'");
    body_compiler_compile(comp, v.as.block.start, v.as.block.len);
}

static bool emit_branch(BodyCompiler* comp, int start, int len, Value* before) {
    size_t n = arrlen(before);
    ptrdiff_t mark = shlen(comp->varibles);
    body_compiler_compile(comp, start, len);
    scope_pop(comp, mark);

    bool ret = comp->returned;
    comp->returned = false;
    if (ret) {
        arrsetlen(comp->stack, n);
        for (size_t i = 0; i < n; i++)
            comp->stack[i] = before[i];
        return true;
    }

    if ((size_t)arrlen(comp->stack) != n)
        compile_error(comp->line, "Branch changed stack size");

    for (size_t i = 0; i < n; i++) {
        Value* v = &comp->stack[i];
        if (value_equal(before[i], *v))
            continue;
        if (before[i].kind != VAL_EXPR || v->kind != VAL_EXPR ||
            v->as.expr.type != before[i].as.expr.type)
            compile_error(comp->line, "Branch changed type on stack");
        char* t = strf("_t%d", comp->tmp_count++);
        fprintf(comp->out, "%s %s = %s;\n", typeToC(v->as.expr.type), t, v->as.expr.expr);
        v->as.expr.expr = t;
    }

    for (size_t i = 0; i < n; i++) {
        if (value_equal(before[i], comp->stack[i]))
            continue;
        fprintf(comp->out, "%s = %s;\n", before[i].as.expr.expr, comp->stack[i].as.expr.expr);
        comp->stack[i] = before[i];
    }
    return false;
}

static void emit_if(BodyCompiler* comp, int else_start, int else_len) {
    Value cond = resolve(comp, popValue(comp));
    Value block = popValue(comp);
    if (block.kind != VAL_BLOCK)
        compile_error(comp->line, "Expected block for 'if'");

    Value* before = NULL;
    for (int i = 0; i < arrlen(comp->stack); i++) {
        Value* v = &comp->stack[i];
        if (v->kind == VAL_EXPR) {
            char* name = strf("_s%d", comp->tmp_count++);
            fprintf(comp->out, "%s %s = %s;\n", typeToC(v->as.expr.type), name, v->as.expr.expr);
            v->as.expr.expr = name;
        }
        arrput(before, *v);
    }

    fprintf(comp->out, "if(%s){\n", cond.as.expr.expr);
    bool then_ret = emit_branch(comp, block.as.block.start, block.as.block.len, before);

    bool else_ret = false;
    if (else_len >= 0) {
        fputs("} else {\n", comp->out);
        else_ret = emit_branch(comp, else_start, else_len, before);
    }

    fputs("}\n", comp->out);
    comp->returned = then_ret && else_ret;
    arrfree(before);
}

static void emit_call(BodyCompiler* comp, char* name) {
    BlockContext ctx = shget(comp->func, name);
    size_t argc = arrlen(ctx.sig.inputs);
    Value* argv = NULL;
    for (size_t i = 0; i < argc; i++) {
        size_t sigIdx = argc - 1 - i;
        Value val = resolve(comp, popValue(comp));
        if (val.kind != VAL_EXPR)
            compile_error(comp->line, "Expected expression as argument of %s", name);
        if (val.as.expr.type != ctx.sig.inputs[sigIdx])
            compile_error(comp->line, "Type missmatch for arg %zu in %s expected %s got %s", sigIdx,
                          name, typeToStr(ctx.sig.inputs[sigIdx]), typeToStr(val.as.expr.type));
        arrput(argv, val);
    }

    char* call = strf("f_%s(", ctx.name);
    for (size_t i = 0; i < argc; i++)
        call = strf("%s%s%s", call, i ? ", " : "", argv[argc - 1 - i].as.expr.expr);
    call = strf("%s)", call);
    arrfree(argv);

    if (arrlen(ctx.sig.outputs) == 0) {
        fprintf(comp->out, "%s;\n", call);
    } else if (arrlen(ctx.sig.outputs) == 1) {
        char* t = strf("_t%d", comp->tmp_count++);
        fprintf(comp->out, "%s %s = %s;\n", typeToC(ctx.sig.outputs[0]), t, call);
        pushValue(comp,
                  (Value){.kind = VAL_EXPR, .as.expr = {.type = ctx.sig.outputs[0], .expr = t}});
    }
}
static Value* spill_stack(BodyCompiler* comp) {
    Value* copy = NULL;

    for (int i = 0; i < arrlen(comp->stack); i++) {
        Value* v = &comp->stack[i];

        if (v->kind == VAL_IDENT)
            *v = resolve(comp, *v);

        if (v->kind == VAL_EXPR && strncmp(v->as.expr.expr, "_s", 2) != 0) {
            char* name = strf("_s%d", comp->tmp_count++);
            fprintf(comp->out, "%s %s = %s;\n", typeToC(v->as.expr.type), name, v->as.expr.expr);
            v->as.expr.expr = name;
        }

        arrput(copy, *v);
    }
    return copy;
}

static void emit_while(BodyCompiler* comp) {
    Value cond = popValue(comp);
    Value body = popValue(comp);
    if (cond.kind != VAL_BLOCK || body.kind != VAL_BLOCK)
        compile_error(comp->line, "'while' expects two blocks");

    Value* before = spill_stack(comp);
    fputs("while(1){\n", comp->out);

    ptrdiff_t mark = shlen(comp->varibles);
    body_compiler_compile(comp, cond.as.block.start, cond.as.block.len);
    scope_pop(comp, mark);
    if (arrlen(comp->stack) != arrlen(before) + 1)
        compile_error(comp->line, "'while' condition must push one value");
    Value c = resolve(comp, popValue(comp));
    for (int i = 0; i < arrlen(before); i++)
        if (!value_equal(before[i], comp->stack[i]))
            compile_error(comp->line, "'while' condition changed stack");

    fprintf(comp->out, "if(!%s)\nbreak;\n", c.as.expr.expr);
    emit_branch(comp, body.as.block.start, body.as.block.len, before);
    fputs("}\n", comp->out);
    arrfree(before);
}

static void emit_set(BodyCompiler* comp) {
    Value name = popValue(comp);
    if(name.kind != VAL_IDENT)
        compile_error(comp->line, "'!' expects a variable name");
    Value value = resolve(comp, popValue(comp));
    if (shgeti(comp->varibles, name.as.ident.name) == -1)
        compile_error(comp->line, "Undefined varible for 'set'");
    int idx = shgeti(comp->varibles, name.as.ident.name);
    if (comp->varibles[idx].value != value.as.expr.type)
        compile_error(comp->line, "Type missmatch for 'set' expected %s got %s",
                      typeToStr(comp->varibles[idx].value), typeToStr(value.as.expr.type));
    Value* copy = spill_stack(comp);
    arrfree(copy);
    fprintf(comp->out, "v_%s = %s;\n", name.as.ident.name, value.as.expr.expr);
}

static void emit_to(BodyCompiler* comp) {
    Value type = popValue(comp);
    Value val = resolve(comp, popValue(comp));
    if (type.kind != VAL_TYPE)
        compile_error(comp->line, "Expected a type");
    Value new = (Value){.kind = VAL_EXPR,
                        .as.expr = (ExprValue){
                            .expr = strf("(%s)(%s)", typeToC(type.as.type.type), val.as.expr.expr),
                            .type = type.as.type.type}};
    arrput(comp->stack, new);
}

static void emit_sleep(BodyCompiler* comp) {
    Value time = resolve(comp, popValue(comp));
    fprintf(comp->out, "sleep_ms(%s);\n", time.as.expr.expr);
}

static void body_compiler_compile(BodyCompiler* comp, int start, int len) {
    int end = start + len;
    for (int i = start; i < end; i++) {
        Token token = comp->tokens[i];
        comp->line = token.line;
        if (comp->returned)
            compile_error(comp->line, "Unreachable code after 'ret'");
        switch (token.tokType) {
        case TOKEN_STRING:  emit_string(comp, token); break;
        case TOKEN_NUM:     emit_num(comp, token); break;
        case TOKEN_FLOAT:   emit_float(comp, token); break;
        case TOKEN_PRINT:   emit_print(comp); break;
        case TOKEN_PRINTLN: emit_println(comp); break;
        case TOKEN_IDENT:   emit_ident(comp, token); break;
        case TOKEN_TYPE:    emit_type(comp, token); break;
        case TOKEN_LET:     emit_let(comp); break;
        case TOKEN_DO:      emit_do(comp); break;
        case TOKEN_PLUS:    emit_binary(comp, strf("+")); break;
        case TOKEN_MINUS:   emit_binary(comp, strf("-")); break;
        case TOKEN_STAR:    emit_binary(comp, strf("*")); break;
        case TOKEN_SLASH:   emit_binary(comp, strf("/")); break;
        case TOKEN_GT:      emit_binary(comp, strf(">")); break;
        case TOKEN_LT:      emit_binary(comp, strf("<")); break;
        case TOKEN_GE:      emit_binary(comp, strf(">=")); break;
        case TOKEN_LE:      emit_binary(comp, strf("<=")); break;
        case TOKEN_EQ:      emit_binary(comp, "=="); break;
        case TOKEN_NE:      emit_binary(comp, "!="); break;
        case TOKEN_MOD:     emit_binary(comp, "%"); break;
        case TOKEN_OR:      emit_binary(comp, "||"); break;
        case TOKEN_AND:     emit_binary(comp, "&&"); break;
        case TOKEN_RET:     emit_ret(comp); break;
        case TOKEN_WHILE:   emit_while(comp); break;
        case TOKEN_SLEEP:   emit_sleep(comp); break;
        case TOKEN_TO:      emit_to(comp); break;
        case TOKEN_SET:     emit_set(comp); break;
        case TOKEN_IF:      {
            int else_start = 0, else_len = -1;
            if (i + 1 < end && comp->tokens[i + 1].tokType == TOKEN_LBLOCK) {
                int match = find_matching(comp->tokens, i + 1);
                if (match != -1 && match + 1 < end &&
                    comp->tokens[match + 1].tokType == TOKEN_ELSE) {
                    else_start = i + 2;
                    else_len = match - i - 2;
                    i = match + 1;
                }
            }
            emit_if(comp, else_start, else_len);
            break;
        }
        case TOKEN_ELSE:   compile_error(comp->line, "'else' without 'if'"); break;
        case TOKEN_LBLOCK: {
            int match = find_matching(comp->tokens, i);
            if (match == -1)
                compile_error(comp->line, "Unclosed '{'");
            Value v = {.kind = VAL_BLOCK,
                       .as.block = {
                           .len = match - i - 1, // -1 for }
                           .start = i + 1        // +1 for {
                       }};
            arrput(comp->stack, v);
            i = match;
            break;
        }
        default: compile_error(comp->line, "Unexpected token");
        }
        DUMP(comp, token);
    }
}

static void body_compiler_free(BodyCompiler* com) {
    arrfree(com->stack);
    shfree(com->varibles);
}

void compile_file(const char* srcPath, const char* outBin) {
    char* outC = strf("%s.c", outBin);
    size_t len;
    char* data = read_file(srcPath, &len);
    if (!data) {
        fprintf(stderr, "failed to open file: %s\n", srcPath);
        return;
    }

    Token* tokens = tokenize(data);

    CodeOutput output;
    code_out_init(&output);
    Program pr;
    BlockParser parser = block_parser_new(tokens);
    block_parser_parse(&parser, &pr);

    compile_blocks(pr.blocks, pr.funcs, &output);

    code_out_write(&output, outC);

    run_cc(outC, outBin);
    
    if (remove(outC) != 0) {
        perror("Failed to remove temporary C file");
    }

    program_free(&pr);

    arrfree(tokens);
    free(data);
    strings_free();
}
