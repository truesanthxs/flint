#include "type.h"

#include <stddef.h>

const char *fl_type_name(FlType type) {
    static const char *const names[] = {
        "invalid", "i8", "i16", "i32", "i64", "u8", "u16", "u32", "u64",
        "f32", "f64", "bool", "char", "string", "void"
    };
    if ((size_t)type >= sizeof(names) / sizeof(names[0])) return "invalid";
    return names[type];
}

bool fl_type_is_integer(FlType type) {
    return type >= FL_TYPE_I8 && type <= FL_TYPE_U64;
}

bool fl_type_is_backend_supported(FlType type) {
    return type == FL_TYPE_I32 || type == FL_TYPE_I64 || type == FL_TYPE_BOOL ||
           type == FL_TYPE_STRING || type == FL_TYPE_VOID;
}
