#include "ir.h"

#include <limits.h>
#include <stdint.h>

static int fold_pair(FlIrInstruction *left, FlIrInstruction *right,
                     FlIrInstruction *operation, long long *result) {
    if (left->opcode != FL_IR_PUSH_INTEGER || right->opcode != FL_IR_PUSH_INTEGER) return 0;
    long long a = left->integer;
    long long b = right->integer;
    switch (operation->opcode) {
        case FL_IR_ADD:
            if ((b > 0 && a > LLONG_MAX - b) || (b < 0 && a < LLONG_MIN - b)) return 0;
            *result = a + b;
            if (operation->type == FL_TYPE_I32 && (*result < INT32_MIN || *result > INT32_MAX)) return 0;
            return 1;
        case FL_IR_SUBTRACT:
            if ((b < 0 && a > LLONG_MAX + b) || (b > 0 && a < LLONG_MIN + b)) return 0;
            *result = a - b;
            if (operation->type == FL_TYPE_I32 && (*result < INT32_MIN || *result > INT32_MAX)) return 0;
            return 1;
        case FL_IR_DIVIDE:
            if (b == 0 || (a == LLONG_MIN && b == -1)) return 0;
            *result = a / b; return 1;
        case FL_IR_MODULO:
            if (b == 0 || (a == LLONG_MIN && b == -1)) return 0;
            *result = a % b; return 1;
        case FL_IR_EQUAL: *result = a == b; return 1;
        case FL_IR_NOT_EQUAL: *result = a != b; return 1;
        case FL_IR_LESS: *result = a < b; return 1;
        case FL_IR_LESS_EQUAL: *result = a <= b; return 1;
        case FL_IR_GREATER: *result = a > b; return 1;
        case FL_IR_GREATER_EQUAL: *result = a >= b; return 1;
        default: return 0;
    }
}

void fl_optimize_ir(FlIrProgram *program) {
    for (FlIrFunction *function = program->functions; function != NULL; function = function->next) {
        FlIrInstruction **link = &function->first;
        while (*link != NULL && (*link)->next != NULL && (*link)->next->next != NULL) {
            FlIrInstruction *left = *link;
            FlIrInstruction *right = left->next;
            FlIrInstruction *operation = right->next;
            long long value;
            if (fold_pair(left, right, operation, &value)) {
                left->integer = value;
                left->next = operation->next;
                if (function->last == operation) function->last = left;
            } else {
                link = &(*link)->next;
            }
        }
    }
}
