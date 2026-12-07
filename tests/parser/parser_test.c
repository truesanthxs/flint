#include "parser.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void test_function_and_precedence(void) {
    const char source[] =
        "fn add(a: i32, b: i32) -> i32 { return a + b * 2 }\n"
        "main { let result = add(10, 20) print(result) }";
    FlAstArena *arena = fl_ast_arena_create();
    FlProgram program = {0};
    FlParseError error = {0};
    assert(arena != NULL);
    assert(fl_parse_program(source, strlen(source), arena, &program, &error));
    assert(program.functions != NULL);
    assert(strcmp(program.functions->name, "add") == 0);
    assert(program.functions->parameter_count == 2);
    assert(program.functions->return_type == FL_TYPE_I32);
    assert(program.main_block != NULL);
    assert(program.main_block->first->kind == FL_STMT_LET);
    assert(program.main_block->first->as.binding.initializer->kind == FL_EXPR_CALL);
    fl_ast_arena_destroy(arena);
}

static void test_parse_error_location(void) {
    const char source[] = "main { let x = }";
    FlAstArena *arena = fl_ast_arena_create();
    FlProgram program = {0};
    FlParseError error = {0};
    assert(arena != NULL);
    assert(!fl_parse_program(source, strlen(source), arena, &program, &error));
    assert(error.message[0] != '\0');
    assert(error.span.line == 1);
    fl_ast_arena_destroy(arena);
}

int main(void) {
    test_function_and_precedence();
    test_parse_error_location();
    puts("parser tests passed");
    return 0;
}
