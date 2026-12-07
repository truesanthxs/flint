#ifndef FLINT_IR_H
#define FLINT_IR_H

#include "ast.h"
#include <stddef.h>

typedef enum {
    FL_IR_PUSH_INTEGER, FL_IR_PUSH_STRING, FL_IR_PUSH_BOOLEAN,
    FL_IR_LOAD_LOCAL, FL_IR_STORE_LOCAL, FL_IR_DROP,
    FL_IR_ADD, FL_IR_SUBTRACT, FL_IR_MULTIPLY, FL_IR_DIVIDE, FL_IR_MODULO,
    FL_IR_EQUAL, FL_IR_NOT_EQUAL, FL_IR_LESS, FL_IR_LESS_EQUAL,
    FL_IR_GREATER, FL_IR_GREATER_EQUAL, FL_IR_AND, FL_IR_OR, FL_IR_NOT, FL_IR_NEGATE,
    FL_IR_CALL, FL_IR_PRINT, FL_IR_LABEL, FL_IR_JUMP, FL_IR_JUMP_IF_ZERO,
    FL_IR_RETURN
} FlIrOpcode;

typedef struct FlIrInstruction FlIrInstruction;
typedef struct FlIrFunction FlIrFunction;

struct FlIrInstruction {
    FlIrOpcode opcode;
    FlSpan span;
    long long integer;
    size_t slot;
    size_t count;
    unsigned label;
    FlType type;
    const char *text;
    FlIrInstruction *next;
};

struct FlIrFunction {
    const char *name;
    FlType return_type;
    size_t parameter_count;
    FlType *parameter_types;
    size_t local_count;
    FlIrInstruction *first;
    FlIrInstruction *last;
    FlIrFunction *next;
};

typedef struct {
    FlIrFunction *functions;
    FlIrFunction *last_function;
} FlIrProgram;

typedef struct FlAstArena FlIrArena;

int fl_lower_to_ir(FlProgram *program, FlIrArena *arena, FlIrProgram *ir,
                   char *error, size_t error_capacity);
void fl_optimize_ir(FlIrProgram *program);

#endif
