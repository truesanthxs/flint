#ifndef FLINT_SEMANTIC_H
#define FLINT_SEMANTIC_H

#include "ast.h"
#include <stdbool.h>

typedef struct {
    char message[256];
    FlSpan span;
} FlSemanticError;

bool fl_analyze_program(FlProgram *program, FlSemanticError *error);

#endif
