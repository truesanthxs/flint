#ifndef FLINT_PARSER_H
#define FLINT_PARSER_H

#include "ast.h"

#include <stdbool.h>

typedef struct {
    char message[256];
    FlSpan span;
} FlParseError;

bool fl_parse_program(const char *source, size_t length, FlAstArena *arena,
                      FlProgram *program, FlParseError *error);

#endif
