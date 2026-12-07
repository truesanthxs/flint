#include "ir.h"

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

typedef struct Variable Variable;
struct Variable { const char *name; size_t slot; FlType type; Variable *next; };
typedef struct LoopTarget LoopTarget;
struct LoopTarget { unsigned break_label; unsigned continue_label; LoopTarget *parent; };

typedef struct {
    FlIrArena *arena;
    FlIrFunction *function;
    Variable *variables;
    LoopTarget *loop;
    unsigned next_label;
    char *error;
    size_t error_capacity;
} Lowerer;

static void set_error(Lowerer *lowerer, const char *message) {
    if (lowerer->error[0] == '\0') snprintf(lowerer->error, lowerer->error_capacity, "%s", message);
}

static FlIrInstruction *emit(Lowerer *lowerer, FlIrOpcode opcode, FlSpan span) {
    FlIrInstruction *instruction = fl_ast_alloc(lowerer->arena, sizeof(*instruction));
    if (instruction == NULL) { set_error(lowerer, "out of memory while lowering IR"); return NULL; }
    instruction->opcode = opcode;
    instruction->span = span;
    if (lowerer->function->last == NULL) lowerer->function->first = instruction;
    else lowerer->function->last->next = instruction;
    lowerer->function->last = instruction;
    return instruction;
}

static unsigned new_label(Lowerer *lowerer) { return lowerer->next_label++; }

static size_t add_local(Lowerer *lowerer, const char *name, FlType type) {
    Variable *variable = fl_ast_alloc(lowerer->arena, sizeof(*variable));
    if (variable == NULL) { set_error(lowerer, "out of memory while allocating local"); return 0; }
    variable->name = name;
    variable->slot = lowerer->function->local_count++;
    variable->type = type;
    variable->next = lowerer->variables;
    lowerer->variables = variable;
    return variable->slot;
}

static Variable *find_local(Lowerer *lowerer, const char *name) {
    for (Variable *variable = lowerer->variables; variable != NULL; variable = variable->next)
        if (strcmp(variable->name, name) == 0) return variable;
    return NULL;
}

static void lower_expression(Lowerer *lowerer, FlExpr *expression);
static void lower_block(Lowerer *lowerer, FlBlock *block);

static void lower_expression(Lowerer *lowerer, FlExpr *expression) {
    if (expression == NULL || lowerer->error[0] != '\0') return;
    FlIrInstruction *instruction;
    switch (expression->kind) {
        case FL_EXPR_INTEGER:
            instruction = emit(lowerer, FL_IR_PUSH_INTEGER, expression->span);
            if (instruction != NULL) { instruction->integer = expression->as.integer; instruction->type = expression->type; }
            break;
        case FL_EXPR_STRING:
            instruction = emit(lowerer, FL_IR_PUSH_STRING, expression->span);
            if (instruction != NULL) instruction->text = expression->as.string;
            break;
        case FL_EXPR_BOOLEAN:
            instruction = emit(lowerer, FL_IR_PUSH_BOOLEAN, expression->span);
            if (instruction != NULL) instruction->integer = expression->as.boolean;
            break;
        case FL_EXPR_NAME: {
            Variable *variable = find_local(lowerer, expression->as.name);
            if (variable == NULL) { set_error(lowerer, "IR lowering could not resolve local variable"); return; }
            instruction = emit(lowerer, FL_IR_LOAD_LOCAL, expression->span);
            if (instruction != NULL) { instruction->slot = variable->slot; instruction->type = variable->type; }
            break;
        }
        case FL_EXPR_UNARY:
            lower_expression(lowerer, expression->as.unary.operand);
            instruction = emit(lowerer, expression->as.unary.op == FL_TOK_BANG ? FL_IR_NOT : FL_IR_NEGATE, expression->span);
            if (instruction != NULL) instruction->type = expression->as.unary.operand->type;
            break;
        case FL_EXPR_BINARY: {
            FlTokenKind op = expression->as.binary.op;
            if (op == FL_TOK_AND_AND || op == FL_TOK_OR_OR) {
                unsigned short_label = new_label(lowerer);
                unsigned end_label = new_label(lowerer);
                lower_expression(lowerer, expression->as.binary.left);
                instruction = emit(lowerer, FL_IR_JUMP_IF_ZERO, expression->span);
                if (instruction != NULL) instruction->label = short_label;
                if (op == FL_TOK_OR_OR) {
                    instruction = emit(lowerer, FL_IR_PUSH_BOOLEAN, expression->span);
                    if (instruction != NULL) instruction->integer = 1;
                    instruction = emit(lowerer, FL_IR_JUMP, expression->span);
                    if (instruction != NULL) instruction->label = end_label;
                    instruction = emit(lowerer, FL_IR_LABEL, expression->span);
                    if (instruction != NULL) instruction->label = short_label;
                    lower_expression(lowerer, expression->as.binary.right);
                } else {
                    lower_expression(lowerer, expression->as.binary.right);
                    instruction = emit(lowerer, FL_IR_JUMP, expression->span);
                    if (instruction != NULL) instruction->label = end_label;
                    instruction = emit(lowerer, FL_IR_LABEL, expression->span);
                    if (instruction != NULL) instruction->label = short_label;
                    instruction = emit(lowerer, FL_IR_PUSH_BOOLEAN, expression->span);
                    if (instruction != NULL) instruction->integer = 0;
                }
                instruction = emit(lowerer, FL_IR_LABEL, expression->span);
                if (instruction != NULL) instruction->label = end_label;
                break;
            }
            lower_expression(lowerer, expression->as.binary.left);
            lower_expression(lowerer, expression->as.binary.right);
            static const struct { FlTokenKind token; FlIrOpcode opcode; } operators[] = {
                {FL_TOK_PLUS, FL_IR_ADD}, {FL_TOK_MINUS, FL_IR_SUBTRACT},
                {FL_TOK_STAR, FL_IR_MULTIPLY}, {FL_TOK_SLASH, FL_IR_DIVIDE},
                {FL_TOK_PERCENT, FL_IR_MODULO}, {FL_TOK_EQUAL_EQUAL, FL_IR_EQUAL},
                {FL_TOK_BANG_EQUAL, FL_IR_NOT_EQUAL}, {FL_TOK_LESS, FL_IR_LESS},
                {FL_TOK_LESS_EQUAL, FL_IR_LESS_EQUAL}, {FL_TOK_GREATER, FL_IR_GREATER},
                {FL_TOK_GREATER_EQUAL, FL_IR_GREATER_EQUAL}
            };
            for (size_t i = 0; i < sizeof(operators) / sizeof(operators[0]); ++i)
                if (operators[i].token == op) {
                    instruction = emit(lowerer, operators[i].opcode, expression->span);
                    if (instruction != NULL) instruction->type = expression->as.binary.left->type;
                    return;
                }
            set_error(lowerer, "unsupported binary operator in IR");
            break;
        }
        case FL_EXPR_CALL:
            if (strcmp(expression->as.call.name, "print") == 0) {
                if (expression->as.call.arguments != NULL)
                    lower_expression(lowerer, expression->as.call.arguments->expression);
                instruction = emit(lowerer, FL_IR_PRINT, expression->span);
                if (instruction != NULL && expression->as.call.arguments != NULL)
                    instruction->type = expression->as.call.arguments->expression->type;
                return;
            }
            for (FlExprList *argument = expression->as.call.arguments; argument != NULL; argument = argument->next)
                lower_expression(lowerer, argument->expression);
            instruction = emit(lowerer, FL_IR_CALL, expression->span);
            if (instruction != NULL) {
                instruction->text = expression->as.call.name;
                instruction->count = expression->as.call.argument_count;
                instruction->type = expression->type;
            }
            break;
    }
}

static void lower_statement(Lowerer *lowerer, FlStmt *statement) {
    FlIrInstruction *instruction;
    switch (statement->kind) {
        case FL_STMT_LET: {
            lower_expression(lowerer, statement->as.binding.initializer);
            FlType type = statement->as.binding.initializer->type;
            size_t slot = add_local(lowerer, statement->as.binding.name, type);
            instruction = emit(lowerer, FL_IR_STORE_LOCAL, statement->span);
            if (instruction != NULL) { instruction->slot = slot; instruction->type = type; }
            break;
        }
        case FL_STMT_ASSIGN: {
            lower_expression(lowerer, statement->as.assignment.value);
            Variable *variable = find_local(lowerer, statement->as.assignment.name);
            if (variable == NULL) { set_error(lowerer, "IR lowering could not find assignment target"); return; }
            instruction = emit(lowerer, FL_IR_STORE_LOCAL, statement->span);
            if (instruction != NULL) { instruction->slot = variable->slot; instruction->type = variable->type; }
            break;
        }
        case FL_STMT_PRINT:
            lower_expression(lowerer, statement->as.print_value);
            instruction = emit(lowerer, FL_IR_PRINT, statement->span);
            if (instruction != NULL) instruction->type = statement->as.print_value->type;
            break;
        case FL_STMT_RETURN:
            if (statement->as.return_value != NULL) lower_expression(lowerer, statement->as.return_value);
            instruction = emit(lowerer, FL_IR_RETURN, statement->span);
            if (instruction != NULL) instruction->type = statement->as.return_value == NULL ?
                FL_TYPE_VOID : lowerer->function->return_type;
            break;
        case FL_STMT_IF: {
            unsigned else_label = new_label(lowerer), end_label = new_label(lowerer);
            lower_expression(lowerer, statement->as.conditional.condition);
            instruction = emit(lowerer, FL_IR_JUMP_IF_ZERO, statement->span);
            if (instruction != NULL) instruction->label = else_label;
            lower_block(lowerer, statement->as.conditional.then_block);
            instruction = emit(lowerer, FL_IR_JUMP, statement->span);
            if (instruction != NULL) instruction->label = end_label;
            instruction = emit(lowerer, FL_IR_LABEL, statement->span);
            if (instruction != NULL) instruction->label = else_label;
            if (statement->as.conditional.else_block != NULL)
                lower_block(lowerer, statement->as.conditional.else_block);
            instruction = emit(lowerer, FL_IR_LABEL, statement->span);
            if (instruction != NULL) instruction->label = end_label;
            break;
        }
        case FL_STMT_WHILE: {
            unsigned begin = new_label(lowerer), end = new_label(lowerer);
            instruction = emit(lowerer, FL_IR_LABEL, statement->span);
            if (instruction != NULL) instruction->label = begin;
            lower_expression(lowerer, statement->as.while_loop.condition);
            instruction = emit(lowerer, FL_IR_JUMP_IF_ZERO, statement->span);
            if (instruction != NULL) instruction->label = end;
            LoopTarget target = {end, begin, lowerer->loop}; lowerer->loop = &target;
            lower_block(lowerer, statement->as.while_loop.body);
            lowerer->loop = target.parent;
            instruction = emit(lowerer, FL_IR_JUMP, statement->span);
            if (instruction != NULL) instruction->label = begin;
            instruction = emit(lowerer, FL_IR_LABEL, statement->span);
            if (instruction != NULL) instruction->label = end;
            break;
        }
        case FL_STMT_RANGE: {
            Variable *saved_variables = lowerer->variables;
            FlType range_type = statement->as.range_loop.start->type;
            size_t index_slot = add_local(lowerer, statement->as.range_loop.name, range_type);
            lower_expression(lowerer, statement->as.range_loop.start);
            instruction = emit(lowerer, FL_IR_STORE_LOCAL, statement->span);
            if (instruction != NULL) { instruction->slot = index_slot; instruction->type = range_type; }
            size_t end_slot = lowerer->function->local_count++;
            lower_expression(lowerer, statement->as.range_loop.end);
            instruction = emit(lowerer, FL_IR_STORE_LOCAL, statement->span);
            if (instruction != NULL) { instruction->slot = end_slot; instruction->type = range_type; }
            unsigned begin = new_label(lowerer), end = new_label(lowerer), increment = new_label(lowerer);
            instruction = emit(lowerer, FL_IR_LABEL, statement->span); if (instruction) instruction->label = begin;
            instruction = emit(lowerer, FL_IR_LOAD_LOCAL, statement->span); if (instruction) { instruction->slot = index_slot; instruction->type = range_type; }
            instruction = emit(lowerer, FL_IR_LOAD_LOCAL, statement->span); if (instruction) { instruction->slot = end_slot; instruction->type = range_type; }
            instruction = emit(lowerer, FL_IR_LESS, statement->span); if (instruction) instruction->type = range_type;
            instruction = emit(lowerer, FL_IR_JUMP_IF_ZERO, statement->span); if (instruction) instruction->label = end;
            LoopTarget target = {end, increment, lowerer->loop}; lowerer->loop = &target;
            lower_block(lowerer, statement->as.range_loop.body);
            lowerer->loop = target.parent;
            instruction = emit(lowerer, FL_IR_LABEL, statement->span); if (instruction) instruction->label = increment;
            instruction = emit(lowerer, FL_IR_LOAD_LOCAL, statement->span); if (instruction) { instruction->slot = index_slot; instruction->type = range_type; }
            instruction = emit(lowerer, FL_IR_PUSH_INTEGER, statement->span); if (instruction) { instruction->integer = 1; instruction->type = range_type; }
            instruction = emit(lowerer, FL_IR_ADD, statement->span); if (instruction) instruction->type = range_type;
            instruction = emit(lowerer, FL_IR_STORE_LOCAL, statement->span); if (instruction) { instruction->slot = index_slot; instruction->type = range_type; }
            instruction = emit(lowerer, FL_IR_JUMP, statement->span); if (instruction) instruction->label = begin;
            instruction = emit(lowerer, FL_IR_LABEL, statement->span); if (instruction) instruction->label = end;
            lowerer->variables = saved_variables;
            break;
        }
        case FL_STMT_BREAK: case FL_STMT_CONTINUE:
            if (lowerer->loop == NULL) { set_error(lowerer, "loop control outside loop during IR lowering"); return; }
            instruction = emit(lowerer, FL_IR_JUMP, statement->span);
            if (instruction != NULL) instruction->label = statement->kind == FL_STMT_BREAK ?
                lowerer->loop->break_label : lowerer->loop->continue_label;
            break;
        case FL_STMT_EXPRESSION:
            lower_expression(lowerer, statement->as.expression);
            if (statement->as.expression->type != FL_TYPE_VOID)
                emit(lowerer, FL_IR_DROP, statement->span);
            break;
        case FL_STMT_BLOCK:
            lower_block(lowerer, statement->as.block);
            break;
    }
}

static void lower_block(Lowerer *lowerer, FlBlock *block) {
    Variable *saved_variables = lowerer->variables;
    for (FlStmt *statement = block->first; statement != NULL; statement = statement->next)
        lower_statement(lowerer, statement);
    lowerer->variables = saved_variables;
}

static FlIrFunction *lower_function(Lowerer *lowerer, const char *name, FlType result,
                                    FlParameter *parameters, size_t parameter_count,
                                    FlBlock *body) {
    FlIrFunction *function = fl_ast_alloc(lowerer->arena, sizeof(*function));
    if (function == NULL) { set_error(lowerer, "out of memory while creating IR function"); return NULL; }
    function->name = name;
    function->return_type = result;
    function->parameter_count = parameter_count;
    if (parameter_count != 0) {
        function->parameter_types = fl_ast_alloc(lowerer->arena, parameter_count * sizeof(FlType));
        if (function->parameter_types == NULL) { set_error(lowerer, "out of memory while recording function parameter types"); return NULL; }
    }
    lowerer->function = function;
    lowerer->variables = NULL;
    lowerer->loop = NULL;
    size_t parameter_index = 0;
    for (FlParameter *parameter = parameters; parameter != NULL; parameter = parameter->next) {
        function->parameter_types[parameter_index++] = parameter->type;
        add_local(lowerer, parameter->name, parameter->type);
    }
    lower_block(lowerer, body);
    if (result != FL_TYPE_VOID) emit(lowerer, FL_IR_PUSH_INTEGER, body->span);
    FlIrInstruction *return_instruction = emit(lowerer, FL_IR_RETURN, body->span);
    if (return_instruction != NULL) return_instruction->type = result;
    return function;
}

int fl_lower_to_ir(FlProgram *program, FlIrArena *arena, FlIrProgram *ir,
                   char *error, size_t error_capacity) {
    error[0] = '\0';
    Lowerer lowerer = {.arena = arena, .error = error, .error_capacity = error_capacity};
    for (FlFunction *source_function = program->functions; source_function != NULL; source_function = source_function->next) {
        FlIrFunction *function = lower_function(&lowerer, source_function->name,
            source_function->return_type, source_function->parameters,
            source_function->parameter_count, source_function->body);
        if (function == NULL || error[0] != '\0') return 0;
        if (ir->last_function == NULL) ir->functions = function;
        else ir->last_function->next = function;
        ir->last_function = function;
    }
    FlIrFunction *main_function = lower_function(&lowerer, "main", FL_TYPE_I32, NULL, 0, program->main_block);
    if (main_function == NULL || error[0] != '\0') return 0;
    if (ir->last_function == NULL) ir->functions = main_function;
    else ir->last_function->next = main_function;
    ir->last_function = main_function;
    return 1;
}
