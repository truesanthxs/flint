#include "semantic.h"

#include <stdio.h>
#include <stdint.h>
#include <string.h>

typedef struct {
    const char *name;
    FlType type;
    bool mutable;
    FlSpan span;
} VariableSymbol;

typedef struct {
    FlProgram *program;
    FlSemanticError *error;
    VariableSymbol variables[1024];
    size_t variable_count;
    size_t scope_starts[128];
    size_t scope_depth;
    FlFunction *function;
    unsigned loop_depth;
    bool failed;
} Analyzer;

static void report(Analyzer *analyzer, FlSpan span, const char *message) {
    if (analyzer->failed) return;
    snprintf(analyzer->error->message, sizeof(analyzer->error->message), "%s", message);
    analyzer->error->span = span;
    analyzer->failed = true;
}

static VariableSymbol *find_variable(Analyzer *analyzer, const char *name) {
    for (size_t i = analyzer->variable_count; i > 0; --i) {
        if (strcmp(analyzer->variables[i - 1].name, name) == 0) {
            return &analyzer->variables[i - 1];
        }
    }
    return NULL;
}

static FlFunction *find_function(Analyzer *analyzer, const char *name) {
    for (FlFunction *function = analyzer->program->functions;
         function != NULL; function = function->next) {
        if (strcmp(function->name, name) == 0) return function;
    }
    return NULL;
}

static bool coerce_integer_literal(FlExpr *expression, FlType expected) {
    if (expression != NULL && expression->kind == FL_EXPR_INTEGER &&
        ((expected == FL_TYPE_I32 && expression->as.integer <= INT32_MAX) || expected == FL_TYPE_I64)) {
        expression->type = expected;
        return true;
    }
    return false;
}

static bool coerce_integer_expression(FlExpr *expression, FlType expected) {
    if (expression == NULL || (expected != FL_TYPE_I32 && expected != FL_TYPE_I64)) return false;
    if (coerce_integer_literal(expression, expected)) return true;
    if (expression->type == expected) return true;
    if (expression->kind == FL_EXPR_UNARY && expression->as.unary.op == FL_TOK_MINUS) {
        FlExpr *operand = expression->as.unary.operand;
        if (expected == FL_TYPE_I32 && operand->kind == FL_EXPR_INTEGER &&
            operand->as.integer == (long long)INT32_MAX + 1) {
            operand->type = FL_TYPE_I32;
            expression->type = FL_TYPE_I32;
            return true;
        }
        if (coerce_integer_expression(operand, expected)) {
            expression->type = expected;
            return true;
        }
    }
    if (expression->kind == FL_EXPR_BINARY &&
        (expression->as.binary.op == FL_TOK_PLUS || expression->as.binary.op == FL_TOK_MINUS ||
         expression->as.binary.op == FL_TOK_STAR || expression->as.binary.op == FL_TOK_SLASH ||
         expression->as.binary.op == FL_TOK_PERCENT) &&
        coerce_integer_expression(expression->as.binary.left, expected) &&
        coerce_integer_expression(expression->as.binary.right, expected)) {
        expression->type = expected;
        return true;
    }
    return false;
}

static bool block_returns(FlBlock *block) {
    for (FlStmt *statement = block->first; statement != NULL; statement = statement->next) {
        if (statement->kind == FL_STMT_RETURN) return true;
        if (statement->kind == FL_STMT_BLOCK && block_returns(statement->as.block)) return true;
        if (statement->kind == FL_STMT_IF && statement->as.conditional.else_block != NULL &&
            block_returns(statement->as.conditional.then_block) &&
            block_returns(statement->as.conditional.else_block)) return true;
    }
    return false;
}

static FlType analyze_expression(Analyzer *analyzer, FlExpr *expression);
static void analyze_block(Analyzer *analyzer, FlBlock *block, bool new_scope);

static FlType analyze_call(Analyzer *analyzer, FlExpr *expression) {
    const char *name = expression->as.call.name;
    if (strcmp(name, "print") == 0) {
        if (expression->as.call.argument_count != 1) {
            report(analyzer, expression->span, "print expects exactly one argument");
            return FL_TYPE_INVALID;
        }
        FlType argument_type = analyze_expression(analyzer,
            expression->as.call.arguments->expression);
        if (argument_type != FL_TYPE_STRING && argument_type != FL_TYPE_BOOL &&
            !fl_type_is_integer(argument_type)) {
            report(analyzer, expression->span, "print supports strings, booleans, and integers");
            return FL_TYPE_INVALID;
        }
        return FL_TYPE_VOID;
    }
    FlFunction *function = find_function(analyzer, name);
    if (function == NULL) {
        report(analyzer, expression->span, "call to undefined function");
        return FL_TYPE_INVALID;
    }
    if (expression->as.call.argument_count != function->parameter_count) {
        report(analyzer, expression->span, "function called with the wrong number of arguments");
        return FL_TYPE_INVALID;
    }
    FlParameter *parameter = function->parameters;
    FlExprList *argument = expression->as.call.arguments;
    while (parameter != NULL && argument != NULL) {
        FlType actual_type = analyze_expression(analyzer, argument->expression);
        if (actual_type != parameter->type && coerce_integer_expression(argument->expression, parameter->type))
            actual_type = parameter->type;
        if (actual_type != parameter->type) {
            report(analyzer, argument->expression->span, "function argument type does not match parameter");
            return FL_TYPE_INVALID;
        }
        parameter = parameter->next;
        argument = argument->next;
    }
    return function->return_type;
}

static FlType analyze_expression(Analyzer *analyzer, FlExpr *expression) {
    if (expression == NULL || analyzer->failed) return FL_TYPE_INVALID;
    switch (expression->kind) {
        case FL_EXPR_INTEGER:
            expression->type = expression->as.integer <= INT32_MAX ? FL_TYPE_I32 : FL_TYPE_I64;
            break;
        case FL_EXPR_STRING:
            expression->type = FL_TYPE_STRING;
            break;
        case FL_EXPR_BOOLEAN:
            expression->type = FL_TYPE_BOOL;
            break;
        case FL_EXPR_NAME: {
            VariableSymbol *symbol = find_variable(analyzer, expression->as.name);
            if (symbol == NULL) report(analyzer, expression->span, "use of undefined variable");
            else expression->type = symbol->type;
            break;
        }
        case FL_EXPR_CALL:
            expression->type = analyze_call(analyzer, expression);
            break;
        case FL_EXPR_UNARY: {
            FlType operand_type = analyze_expression(analyzer, expression->as.unary.operand);
            if (expression->as.unary.op == FL_TOK_BANG) {
                if (operand_type != FL_TYPE_BOOL) report(analyzer, expression->span, "logical not requires bool");
                else expression->type = FL_TYPE_BOOL;
            } else if (!fl_type_is_integer(operand_type)) {
                report(analyzer, expression->span, "numeric negation requires an integer");
            } else expression->type = operand_type;
            break;
        }
        case FL_EXPR_BINARY: {
            FlType left = analyze_expression(analyzer, expression->as.binary.left);
            FlType right = analyze_expression(analyzer, expression->as.binary.right);
            FlTokenKind op = expression->as.binary.op;
            if (op == FL_TOK_AND_AND || op == FL_TOK_OR_OR) {
                if (left != FL_TYPE_BOOL || right != FL_TYPE_BOOL)
                    report(analyzer, expression->span, "logical operators require bool operands");
                else expression->type = FL_TYPE_BOOL;
            } else if (op == FL_TOK_PLUS || op == FL_TOK_MINUS || op == FL_TOK_STAR ||
                       op == FL_TOK_SLASH || op == FL_TOK_PERCENT) {
                if (left != right && coerce_integer_expression(expression->as.binary.left, right)) left = right;
                if (left != right && coerce_integer_expression(expression->as.binary.right, left)) right = left;
                if (!fl_type_is_integer(left) || left != right)
                    report(analyzer, expression->span, "arithmetic operands must have the same integer type");
                else expression->type = left;
            } else {
                if (left != right && coerce_integer_expression(expression->as.binary.left, right)) left = right;
                if (left != right && coerce_integer_expression(expression->as.binary.right, left)) right = left;
                if (left != right || left == FL_TYPE_INVALID)
                    report(analyzer, expression->span, "comparison operands must have the same type");
                else if ((op != FL_TOK_EQUAL_EQUAL && op != FL_TOK_BANG_EQUAL && !fl_type_is_integer(left)) ||
                         (left != FL_TYPE_BOOL && !fl_type_is_integer(left)))
                    report(analyzer, expression->span, "comparison is not supported for this type");
                else expression->type = FL_TYPE_BOOL;
            }
            break;
        }
    }
    return expression->type;
}

static void analyze_statement(Analyzer *analyzer, FlStmt *statement) {
    if (analyzer->failed) return;
    switch (statement->kind) {
        case FL_STMT_LET: {
            size_t scope_start = analyzer->scope_depth == 0 ? 0 : analyzer->scope_starts[analyzer->scope_depth - 1];
            for (size_t i = scope_start; i < analyzer->variable_count; ++i) {
                if (strcmp(analyzer->variables[i].name, statement->as.binding.name) == 0) {
                    report(analyzer, statement->span, "duplicate variable in the same scope");
                    return;
                }
            }
            FlType inferred = analyze_expression(analyzer, statement->as.binding.initializer);
            FlType declared = statement->as.binding.annotation;
            if (declared != FL_TYPE_INVALID && inferred != declared &&
                coerce_integer_expression(statement->as.binding.initializer, declared)) inferred = declared;
            if (declared != FL_TYPE_INVALID && inferred != declared) {
                report(analyzer, statement->span, "initializer type does not match variable annotation");
                return;
            }
            FlType type = declared == FL_TYPE_INVALID ? inferred : declared;
            if (!fl_type_is_backend_supported(type)) {
                report(analyzer, statement->span, "this primitive type is not supported by the current backend");
                return;
            }
            if (type == FL_TYPE_VOID || type == FL_TYPE_INVALID) {
                report(analyzer, statement->span, "cannot bind a void or invalid expression");
                return;
            }
            if (analyzer->variable_count == sizeof(analyzer->variables) / sizeof(analyzer->variables[0])) {
                report(analyzer, statement->span, "too many local variables");
                return;
            }
            analyzer->variables[analyzer->variable_count++] = (VariableSymbol){
                statement->as.binding.name, type, statement->as.binding.mutable, statement->span
            };
            break;
        }
        case FL_STMT_ASSIGN: {
            VariableSymbol *symbol = find_variable(analyzer, statement->as.assignment.name);
            if (symbol == NULL) { report(analyzer, statement->span, "assignment to undefined variable"); return; }
            if (!symbol->mutable) { report(analyzer, statement->span, "cannot assign to immutable let binding"); return; }
            FlType value_type = analyze_expression(analyzer, statement->as.assignment.value);
            if (value_type != symbol->type && coerce_integer_expression(statement->as.assignment.value, symbol->type))
                value_type = symbol->type;
            if (value_type != symbol->type)
                report(analyzer, statement->span, "assigned value has an incompatible type");
            break;
        }
        case FL_STMT_PRINT:
            (void)analyze_expression(analyzer, statement->as.print_value);
            break;
        case FL_STMT_RETURN: {
            FlType returned = statement->as.return_value == NULL ? FL_TYPE_VOID :
                analyze_expression(analyzer, statement->as.return_value);
            FlType expected = analyzer->function == NULL ? FL_TYPE_VOID : analyzer->function->return_type;
            if (returned != expected && coerce_integer_expression(statement->as.return_value, expected)) returned = expected;
            if (returned != expected) report(analyzer, statement->span, "return value does not match function result type");
            break;
        }
        case FL_STMT_IF:
            if (analyze_expression(analyzer, statement->as.conditional.condition) != FL_TYPE_BOOL)
                report(analyzer, statement->span, "if condition must have type bool");
            analyze_block(analyzer, statement->as.conditional.then_block, true);
            if (statement->as.conditional.else_block != NULL)
                analyze_block(analyzer, statement->as.conditional.else_block, true);
            break;
        case FL_STMT_WHILE:
            if (analyze_expression(analyzer, statement->as.while_loop.condition) != FL_TYPE_BOOL)
                report(analyzer, statement->span, "while condition must have type bool");
            analyzer->loop_depth++;
            analyze_block(analyzer, statement->as.while_loop.body, true);
            analyzer->loop_depth--;
            break;
        case FL_STMT_RANGE:
            {
            FlType start_type = analyze_expression(analyzer, statement->as.range_loop.start);
            FlType end_type = analyze_expression(analyzer, statement->as.range_loop.end);
            if (start_type != end_type && coerce_integer_expression(statement->as.range_loop.start, end_type))
                start_type = end_type;
            if (start_type != end_type && coerce_integer_expression(statement->as.range_loop.end, start_type))
                end_type = start_type;
            if (!fl_type_is_integer(start_type) || !fl_type_is_integer(end_type) || start_type != end_type) {
                report(analyzer, statement->span, "range bounds must be integers");
                return;
            }
            if (analyzer->variable_count == sizeof(analyzer->variables) / sizeof(analyzer->variables[0])) {
                report(analyzer, statement->span, "too many local variables");
                return;
            }
            size_t scope_start = analyzer->variable_count;
            analyzer->variables[analyzer->variable_count++] = (VariableSymbol){
                statement->as.range_loop.name, start_type, false, statement->span
            };
            analyzer->loop_depth++;
            analyze_block(analyzer, statement->as.range_loop.body, true);
            analyzer->loop_depth--;
            analyzer->variable_count = scope_start;
            break;
            }
        case FL_STMT_BREAK: case FL_STMT_CONTINUE:
            if (analyzer->loop_depth == 0) report(analyzer, statement->span, "loop control used outside a loop");
            break;
        case FL_STMT_EXPRESSION:
            (void)analyze_expression(analyzer, statement->as.expression);
            break;
        case FL_STMT_BLOCK:
            analyze_block(analyzer, statement->as.block, true);
            break;
    }
}

static void analyze_block(Analyzer *analyzer, FlBlock *block, bool new_scope) {
    size_t scope_start = analyzer->variable_count;
    if (new_scope) {
        if (analyzer->scope_depth == sizeof(analyzer->scope_starts) / sizeof(analyzer->scope_starts[0])) {
            report(analyzer, block->span, "maximum lexical scope nesting exceeded");
            return;
        }
        analyzer->scope_starts[analyzer->scope_depth++] = scope_start;
    }
    for (FlStmt *statement = block->first; statement != NULL && !analyzer->failed;
         statement = statement->next) {
        analyze_statement(analyzer, statement);
    }
    if (new_scope) {
        analyzer->variable_count = scope_start;
        if (analyzer->scope_depth != 0) analyzer->scope_depth--;
    }
}

bool fl_analyze_program(FlProgram *program, FlSemanticError *error) {
    Analyzer analyzer = {.program = program, .error = error};
    for (FlFunction *function = program->functions; function != NULL; function = function->next) {
        if (strcmp(function->name, "main") == 0 || strcmp(function->name, "print") == 0) {
            report(&analyzer, function->span, "function name is reserved by the program entry point or runtime");
            return false;
        }
        for (FlFunction *other = function->next; other != NULL; other = other->next) {
            if (strcmp(function->name, other->name) == 0) {
                report(&analyzer, other->span, "duplicate function declaration");
                return false;
            }
        }
        if (!fl_type_is_backend_supported(function->return_type)) {
            report(&analyzer, function->span, "function result type is not supported by the current backend");
            return false;
        }
        for (FlParameter *parameter = function->parameters; parameter != NULL; parameter = parameter->next) {
            if (!fl_type_is_backend_supported(parameter->type) || parameter->type == FL_TYPE_VOID) {
                report(&analyzer, parameter->span, "parameter type is not supported by the current backend");
                return false;
            }
        }
    }
    for (FlFunction *function = program->functions; function != NULL && !analyzer.failed;
         function = function->next) {
        analyzer.function = function;
        analyzer.variable_count = 0;
        analyzer.scope_depth = 0;
        for (FlParameter *parameter = function->parameters; parameter != NULL; parameter = parameter->next) {
            if (find_variable(&analyzer, parameter->name) != NULL) {
                report(&analyzer, parameter->span, "duplicate function parameter");
                break;
            }
            if (analyzer.variable_count == sizeof(analyzer.variables) / sizeof(analyzer.variables[0])) {
                report(&analyzer, parameter->span, "too many function parameters");
                break;
            }
            analyzer.variables[analyzer.variable_count++] = (VariableSymbol){
                parameter->name, parameter->type, false, parameter->span
            };
        }
        if (function->return_type != FL_TYPE_VOID && !block_returns(function->body)) {
            report(&analyzer, function->span, "not all paths return a value");
            break;
        }
        analyze_block(&analyzer, function->body, false);
    }
    analyzer.function = NULL;
    analyzer.variable_count = 0;
    analyzer.scope_depth = 0;
    analyze_block(&analyzer, program->main_block, false);
    return !analyzer.failed;
}
