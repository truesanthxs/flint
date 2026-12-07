#ifndef FLINT_TYPE_H
#define FLINT_TYPE_H

#include <stdbool.h>

typedef enum {
    FL_TYPE_INVALID,
    FL_TYPE_I8, FL_TYPE_I16, FL_TYPE_I32, FL_TYPE_I64,
    FL_TYPE_U8, FL_TYPE_U16, FL_TYPE_U32, FL_TYPE_U64,
    FL_TYPE_F32, FL_TYPE_F64, FL_TYPE_BOOL, FL_TYPE_CHAR,
    FL_TYPE_STRING, FL_TYPE_VOID
} FlType;

const char *fl_type_name(FlType type);
bool fl_type_is_integer(FlType type);
bool fl_type_is_backend_supported(FlType type);

#endif
