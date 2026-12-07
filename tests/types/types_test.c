#include "type.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void) {
    assert(strcmp(fl_type_name(FL_TYPE_I32), "i32") == 0);
    assert(fl_type_is_integer(FL_TYPE_I64));
    assert(!fl_type_is_integer(FL_TYPE_BOOL));
    assert(fl_type_is_backend_supported(FL_TYPE_STRING));
    assert(!fl_type_is_backend_supported(FL_TYPE_F64));
    puts("type tests passed");
    return 0;
}
