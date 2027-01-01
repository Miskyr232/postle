#include "value.h"
#include <string.h>

bool value_equal(Value a, Value b) {
    if (a.kind != b.kind)
        return false;
    switch (a.kind) {
    case VAL_EXPR:
        return (strcmp(a.as.expr.expr, b.as.expr.expr) == 0) && (a.as.expr.type == b.as.expr.type);
    case VAL_TYPE:  return (a.as.type.type == b.as.type.type);
    case VAL_IDENT: return (strcmp(a.as.ident.name, b.as.ident.name) == 0);
    case VAL_BLOCK:
        return (a.as.block.start == b.as.block.start) && (a.as.block.len == b.as.block.len);
    }
    return false;
}
