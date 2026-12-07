#ifndef FLINT_CODEGEN_H
#define FLINT_CODEGEN_H

#include "ir.h"
#include <stdbool.h>
#include <stdio.h>

bool fl_codegen_x86_64(const FlIrProgram *program, FILE *output,
                       char *error, size_t error_capacity);

#endif
