#include "parser.h"
#include "semantic.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static bool analyze_source(const char *source, FlSemanticError *error) {
    FlAstArena *arena = fl_ast_arena_create();
    FlProgram program = {0};
    FlParseError parse_error = {0};
    bool parsed = fl_parse_program(source, strlen(source), arena, &program, &parse_error);
    bool analyzed = parsed && fl_analyze_program(&program, error);
    if (!parsed) snprintf(error->message, sizeof(error->message), "%s", parse_error.message);
    fl_ast_arena_destroy(arena);
    return analyzed;
}

static void test_function_types(void) {
    const char source[] = "fn add(a: i32, b: i32) -> i32 { return a + b } main { let x = add(1, 2) print(x) }";
    FlSemanticError error = {0};
    assert(analyze_source(source, &error));
}

static void test_reject_immutable_assignment(void) {
    const char source[] = "main { let x = 1 x = 2 }";
    FlSemanticError error = {0};
    assert(!analyze_source(source, &error));
    assert(strstr(error.message, "immutable") != NULL);
}

static void test_reject_bad_call(void) {
    const char source[] = "fn id(x: i32) -> i32 { return x } main { let bad = id(true) }";
    FlSemanticError error = {0};
    assert(!analyze_source(source, &error));
    assert(strstr(error.message, "argument type") != NULL);
}

int main(void) {
    test_function_types();
    test_reject_immutable_assignment();
    test_reject_bad_call();
    puts("semantic tests passed");
    return 0;
}
