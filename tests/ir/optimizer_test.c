#include "ir.h"
#include "parser.h"
#include "semantic.h"

#include <assert.h>
#include <stdio.h>

int main(void) {
    FlIrArena *arena = fl_ast_arena_create();
    assert(arena != NULL);
    FlIrFunction *function = fl_ast_alloc(arena, sizeof(*function));
    FlIrInstruction *first = fl_ast_alloc(arena, sizeof(*first));
    FlIrInstruction *second = fl_ast_alloc(arena, sizeof(*second));
    FlIrInstruction *add = fl_ast_alloc(arena, sizeof(*add));
    assert(function != NULL && first != NULL && second != NULL && add != NULL);
    first->opcode = FL_IR_PUSH_INTEGER;
    first->integer = 19;
    first->next = second;
    second->opcode = FL_IR_PUSH_INTEGER;
    second->integer = 23;
    second->next = add;
    add->opcode = FL_IR_ADD;
    function->first = first;
    function->last = add;
    FlIrProgram program = {.functions = function};
    fl_optimize_ir(&program);
    assert(function->first == first);
    assert(function->last == first);
    assert(first->opcode == FL_IR_PUSH_INTEGER);
    assert(first->integer == 42);
    assert(first->next == NULL);
    fl_ast_arena_destroy(arena);

    const char source[] = "fn add(a: i32, b: i32) -> i32 { return a + b } main { let x = add(1, 2) print(x) }";
    arena = fl_ast_arena_create();
    assert(arena != NULL);
    FlProgram syntax_tree = {0};
    FlParseError parse_error = {0};
    FlSemanticError semantic_error = {0};
    assert(fl_parse_program(source, sizeof(source) - 1, arena, &syntax_tree, &parse_error));
    assert(fl_analyze_program(&syntax_tree, &semantic_error));
    FlIrProgram lowered = {0};
    char error[128] = {0};
    assert(fl_lower_to_ir(&syntax_tree, arena, &lowered, error, sizeof(error)));
    assert(lowered.functions != NULL && lowered.functions->next != NULL);
    int found_add = 0;
    int found_call = 0;
    int found_print = 0;
    for (FlIrFunction *ir_function = lowered.functions; ir_function != NULL; ir_function = ir_function->next) {
        for (FlIrInstruction *instruction = ir_function->first; instruction != NULL; instruction = instruction->next) {
            if (instruction->opcode == FL_IR_ADD) found_add = 1;
            if (instruction->opcode == FL_IR_CALL) found_call = 1;
            if (instruction->opcode == FL_IR_PRINT) found_print = 1;
        }
    }
    assert(found_add && found_call && found_print);
    fl_ast_arena_destroy(arena);
    puts("IR optimizer tests passed");
    return 0;
}
