#include "parser.h"
#include "lexer.h"

#include <stdio.h>
#include <errno.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    const char *source;
    FlLexer lexer;
    FlToken current;
    FlAstArena *arena;
    FlParseError *error;
    bool failed;
} Parser;

static void advance(Parser *parser) {
    parser->current = fl_lexer_next(&parser->lexer);
    if (parser->current.kind == FL_TOK_ERROR) {
        snprintf(parser->error->message, sizeof(parser->error->message), "invalid token");
        parser->error->span = parser->current.span;
        parser->failed = true;
    }
}

static bool match(Parser *parser, FlTokenKind kind) {
    if (parser->current.kind != kind) return false;
    advance(parser);
    return true;
}

static bool expect(Parser *parser, FlTokenKind kind) {
    if (match(parser, kind)) return true;
    snprintf(parser->error->message, sizeof(parser->error->message),
             "expected '%s', found '%s'", fl_token_name(kind),
             fl_token_name(parser->current.kind));
    parser->error->span = parser->current.span;
    parser->failed = true;
    return false;
}

static void fail(Parser *parser, const char *message) {
    if (parser->failed) return;
    snprintf(parser->error->message, sizeof(parser->error->message), "%s", message);
    parser->error->span = parser->current.span;
    parser->failed = true;
}

static void *allocate(Parser *parser, size_t size) {
    void *memory = fl_ast_alloc(parser->arena, size);
    if (memory == NULL) fail(parser, "out of memory while building syntax tree");
    return memory;
}

static char *token_text(Parser *parser, FlToken token) {
    return fl_ast_copy_text(parser->arena, parser->source + token.span.offset,
                            token.span.length);
}

static char *decode_string(Parser *parser, FlToken token) {
    size_t source_length = token.span.length - 2;
    char *decoded = fl_ast_alloc(parser->arena, source_length + 1);
    if (decoded == NULL) {
        fail(parser, "out of memory while decoding string literal");
        return NULL;
    }
    const char *contents = parser->source + token.span.offset + 1;
    size_t output_length = 0;
    for (size_t i = 0; i < source_length; ++i) {
        char value = contents[i];
        if (value == '\\') {
            if (++i == source_length) {
                fail(parser, "incomplete escape sequence");
                return NULL;
            }
            switch (contents[i]) {
                case 'n': value = '\n'; break;
                case 'r': value = '\r'; break;
                case 't': value = '\t'; break;
                case '\\': value = '\\'; break;
                case '"': value = '"'; break;
                default:
                    fail(parser, "unsupported string escape sequence");
                    return NULL;
            }
        }
        decoded[output_length++] = value;
    }
    decoded[output_length] = '\0';
    return decoded;
}

static FlType parse_type(Parser *parser) {
    if (parser->current.kind != FL_TOK_IDENTIFIER) {
        fail(parser, "expected a type name");
        return FL_TYPE_INVALID;
    }
    FlToken token = parser->current;
    const char *text = parser->source + token.span.offset;
    size_t length = token.span.length;
    static const char *const names[] = {
        "i8", "i16", "i32", "i64", "u8", "u16", "u32", "u64",
        "f32", "f64", "bool", "char", "string", "void"
    };
    static const FlType types[] = {
        FL_TYPE_I8, FL_TYPE_I16, FL_TYPE_I32, FL_TYPE_I64, FL_TYPE_U8,
        FL_TYPE_U16, FL_TYPE_U32, FL_TYPE_U64, FL_TYPE_F32, FL_TYPE_F64,
        FL_TYPE_BOOL, FL_TYPE_CHAR, FL_TYPE_STRING, FL_TYPE_VOID
    };
    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); ++i) {
        if (strlen(names[i]) == length && memcmp(text, names[i], length) == 0) {
            advance(parser);
            return types[i];
        }
    }
    fail(parser, "unknown type name");
    return FL_TYPE_INVALID;
}

static int precedence(FlTokenKind kind) {
    switch (kind) {
        case FL_TOK_OR_OR: return 1;
        case FL_TOK_AND_AND: return 2;
        case FL_TOK_EQUAL_EQUAL: case FL_TOK_BANG_EQUAL: return 3;
        case FL_TOK_LESS: case FL_TOK_LESS_EQUAL:
        case FL_TOK_GREATER: case FL_TOK_GREATER_EQUAL: return 4;
        case FL_TOK_PLUS: case FL_TOK_MINUS: return 5;
        case FL_TOK_STAR: case FL_TOK_SLASH: case FL_TOK_PERCENT: return 6;
        default: return 0;
    }
}

static FlExpr *parse_expression(Parser *parser, int min_precedence);

static FlExpr *new_expr(Parser *parser, FlExprKind kind, FlSpan span) {
    FlExpr *expression = allocate(parser, sizeof(*expression));
    if (expression != NULL) {
        expression->kind = kind;
        expression->span = span;
        expression->type = FL_TYPE_INVALID;
    }
    return expression;
}

static FlExpr *parse_primary(Parser *parser) {
    FlToken token = parser->current;
    FlExpr *expression = NULL;
    switch (token.kind) {
        case FL_TOK_INTEGER: {
            expression = new_expr(parser, FL_EXPR_INTEGER, token.span);
            if (expression == NULL) return NULL;
            char buffer[64];
            if (token.span.length >= sizeof(buffer)) {
                fail(parser, "integer literal is too large");
                return NULL;
            }
            memcpy(buffer, parser->source + token.span.offset, token.span.length);
            buffer[token.span.length] = '\0';
            errno = 0;
            char *end = NULL;
            expression->as.integer = strtoll(buffer, &end, 10);
            if (errno == ERANGE || end == buffer || *end != '\0') {
                fail(parser, "integer literal is outside the supported range");
                return NULL;
            }
            advance(parser);
            return expression;
        }
        case FL_TOK_STRING:
            expression = new_expr(parser, FL_EXPR_STRING, token.span);
            if (expression == NULL) return NULL;
            expression->as.string = decode_string(parser, token);
            if (expression->as.string == NULL) return NULL;
            advance(parser);
            return expression;
        case FL_TOK_TRUE: case FL_TOK_FALSE:
            expression = new_expr(parser, FL_EXPR_BOOLEAN, token.span);
            if (expression == NULL) return NULL;
            expression->as.boolean = token.kind == FL_TOK_TRUE;
            advance(parser);
            return expression;
        case FL_TOK_IDENTIFIER: {
            expression = new_expr(parser, FL_EXPR_NAME, token.span);
            if (expression == NULL) return NULL;
            expression->as.name = token_text(parser, token);
            advance(parser);
            if (!match(parser, FL_TOK_LPAREN)) return expression;
            FlExpr *call = new_expr(parser, FL_EXPR_CALL, token.span);
            if (call == NULL) return NULL;
            call->as.call.name = expression->as.name;
            FlExprList **tail = &call->as.call.arguments;
            if (parser->current.kind != FL_TOK_RPAREN) {
                do {
                    FlExprList *argument = allocate(parser, sizeof(*argument));
                    if (argument == NULL) return NULL;
                    argument->expression = parse_expression(parser, 1);
                    if (argument->expression == NULL) return NULL;
                    *tail = argument;
                    tail = &argument->next;
                    call->as.call.argument_count++;
                } while (match(parser, FL_TOK_COMMA));
            }
            if (!expect(parser, FL_TOK_RPAREN)) return NULL;
            return call;
        }
        case FL_TOK_LPAREN:
            advance(parser);
            expression = parse_expression(parser, 1);
            if (expression == NULL || !expect(parser, FL_TOK_RPAREN)) return NULL;
            return expression;
        case FL_TOK_FLOAT:
            fail(parser, "floating-point literals are not supported by the current backend");
            return NULL;
        case FL_TOK_CHARACTER:
            fail(parser, "character literals are not supported by the current backend");
            return NULL;
        default:
            fail(parser, "expected an expression");
            return NULL;
    }
}

static FlExpr *parse_unary(Parser *parser) {
    if (parser->current.kind == FL_TOK_MINUS || parser->current.kind == FL_TOK_BANG) {
        FlToken op = parser->current;
        advance(parser);
        FlExpr *expression = new_expr(parser, FL_EXPR_UNARY, op.span);
        if (expression == NULL) return NULL;
        expression->as.unary.op = op.kind;
        expression->as.unary.operand = parse_unary(parser);
        return expression->as.unary.operand == NULL ? NULL : expression;
    }
    return parse_primary(parser);
}

static FlExpr *parse_expression(Parser *parser, int min_precedence) {
    FlExpr *left = parse_unary(parser);
    if (left == NULL) return NULL;
    while (precedence(parser->current.kind) >= min_precedence &&
           precedence(parser->current.kind) > 0) {
        FlToken op = parser->current;
        int op_precedence = precedence(op.kind);
        advance(parser);
        FlExpr *right = parse_expression(parser, op_precedence + 1);
        if (right == NULL) return NULL;
        FlExpr *binary = new_expr(parser, FL_EXPR_BINARY, left->span);
        if (binary == NULL) return NULL;
        binary->as.binary.op = op.kind;
        binary->as.binary.left = left;
        binary->as.binary.right = right;
        left = binary;
    }
    return left;
}

static FlBlock *parse_block(Parser *parser);
static FlStmt *parse_statement(Parser *parser);

static void append_statement(FlBlock *block, FlStmt *statement) {
    if (block->last == NULL) block->first = statement;
    else block->last->next = statement;
    block->last = statement;
}

static FlBlock *parse_block(Parser *parser) {
    FlToken opening = parser->current;
    if (!expect(parser, FL_TOK_LBRACE)) return NULL;
    FlBlock *block = allocate(parser, sizeof(*block));
    if (block == NULL) return NULL;
    block->span = opening.span;
    while (!parser->failed && parser->current.kind != FL_TOK_RBRACE &&
           parser->current.kind != FL_TOK_EOF) {
        while (match(parser, FL_TOK_SEMICOLON)) {}
        if (parser->current.kind == FL_TOK_RBRACE) break;
        FlStmt *statement = parse_statement(parser);
        if (statement == NULL) return NULL;
        append_statement(block, statement);
        while (match(parser, FL_TOK_SEMICOLON)) {}
    }
    if (!expect(parser, FL_TOK_RBRACE)) return NULL;
    return block;
}

static FlStmt *new_stmt(Parser *parser, FlStmtKind kind, FlSpan span) {
    FlStmt *statement = allocate(parser, sizeof(*statement));
    if (statement != NULL) {
        statement->kind = kind;
        statement->span = span;
    }
    return statement;
}

static FlStmt *parse_statement(Parser *parser) {
    FlToken start = parser->current;
    if (start.kind == FL_TOK_LET || start.kind == FL_TOK_VAR) {
        bool mutable = start.kind == FL_TOK_VAR;
        advance(parser);
        if (parser->current.kind != FL_TOK_IDENTIFIER) {
            fail(parser, "expected a variable name");
            return NULL;
        }
        FlToken name = parser->current;
        advance(parser);
        FlType annotation = FL_TYPE_INVALID;
        if (match(parser, FL_TOK_COLON)) annotation = parse_type(parser);
        if (!expect(parser, FL_TOK_EQUAL)) return NULL;
        FlStmt *statement = new_stmt(parser, FL_STMT_LET, start.span);
        if (statement == NULL) return NULL;
        statement->as.binding.name = token_text(parser, name);
        statement->as.binding.mutable = mutable;
        statement->as.binding.annotation = annotation;
        statement->as.binding.initializer = parse_expression(parser, 1);
        return statement->as.binding.initializer == NULL ? NULL : statement;
    }
    if (start.kind == FL_TOK_RETURN) {
        advance(parser);
        FlStmt *statement = new_stmt(parser, FL_STMT_RETURN, start.span);
        if (statement == NULL) return NULL;
        if (parser->current.kind != FL_TOK_RBRACE && parser->current.kind != FL_TOK_SEMICOLON)
            statement->as.return_value = parse_expression(parser, 1);
        return parser->failed ? NULL : statement;
    }
    if (start.kind == FL_TOK_IF) {
        advance(parser);
        FlStmt *statement = new_stmt(parser, FL_STMT_IF, start.span);
        if (statement == NULL) return NULL;
        statement->as.conditional.condition = parse_expression(parser, 1);
        statement->as.conditional.then_block = parse_block(parser);
        if (match(parser, FL_TOK_ELSE)) {
            if (parser->current.kind == FL_TOK_IF) {
                FlStmt *nested = parse_statement(parser);
                FlBlock *else_block = allocate(parser, sizeof(*else_block));
                if (nested == NULL || else_block == NULL) return NULL;
                append_statement(else_block, nested);
                statement->as.conditional.else_block = else_block;
            } else {
                statement->as.conditional.else_block = parse_block(parser);
            }
        }
        return parser->failed || statement->as.conditional.condition == NULL ||
               statement->as.conditional.then_block == NULL ? NULL : statement;
    }
    if (start.kind == FL_TOK_WHILE) {
        advance(parser);
        FlStmt *statement = new_stmt(parser, FL_STMT_WHILE, start.span);
        if (statement == NULL) return NULL;
        statement->as.while_loop.condition = parse_expression(parser, 1);
        statement->as.while_loop.body = parse_block(parser);
        return parser->failed || statement->as.while_loop.condition == NULL ||
               statement->as.while_loop.body == NULL ? NULL : statement;
    }
    if (start.kind == FL_TOK_LOOP) {
        advance(parser);
        if (parser->current.kind != FL_TOK_IDENTIFIER) {
            fail(parser, "expected range variable name");
            return NULL;
        }
        FlToken name = parser->current;
        advance(parser);
        if (!expect(parser, FL_TOK_IN)) return NULL;
        FlStmt *statement = new_stmt(parser, FL_STMT_RANGE, start.span);
        if (statement == NULL) return NULL;
        statement->as.range_loop.name = token_text(parser, name);
        statement->as.range_loop.start = parse_expression(parser, 1);
        if (!expect(parser, FL_TOK_DOT_DOT)) return NULL;
        statement->as.range_loop.end = parse_expression(parser, 1);
        statement->as.range_loop.body = parse_block(parser);
        return parser->failed || statement->as.range_loop.start == NULL ||
               statement->as.range_loop.end == NULL || statement->as.range_loop.body == NULL ? NULL : statement;
    }
    if (start.kind == FL_TOK_BREAK || start.kind == FL_TOK_CONTINUE) {
        advance(parser);
        return new_stmt(parser, start.kind == FL_TOK_BREAK ? FL_STMT_BREAK : FL_STMT_CONTINUE, start.span);
    }
    if (start.kind == FL_TOK_LBRACE) {
        FlStmt *statement = new_stmt(parser, FL_STMT_BLOCK, start.span);
        if (statement == NULL) return NULL;
        statement->as.block = parse_block(parser);
        return statement->as.block == NULL ? NULL : statement;
    }

    FlExpr *expression = parse_expression(parser, 1);
    if (expression == NULL) return NULL;
    if (match(parser, FL_TOK_EQUAL)) {
        if (expression->kind != FL_EXPR_NAME) {
            fail(parser, "assignment target must be a variable");
            return NULL;
        }
        FlStmt *statement = new_stmt(parser, FL_STMT_ASSIGN, start.span);
        if (statement == NULL) return NULL;
        statement->as.assignment.name = expression->as.name;
        statement->as.assignment.value = parse_expression(parser, 1);
        return statement->as.assignment.value == NULL ? NULL : statement;
    }
    if (expression->kind == FL_EXPR_CALL &&
        strcmp(expression->as.call.name, "print") == 0 &&
        expression->as.call.argument_count == 1) {
        FlStmt *statement = new_stmt(parser, FL_STMT_PRINT, start.span);
        if (statement != NULL) statement->as.print_value = expression->as.call.arguments->expression;
        return statement;
    }
    FlStmt *statement = new_stmt(parser, FL_STMT_EXPRESSION, start.span);
    if (statement != NULL) statement->as.expression = expression;
    return statement;
}

static FlFunction *parse_function(Parser *parser) {
    FlToken start = parser->current;
    advance(parser);
    if (parser->current.kind != FL_TOK_IDENTIFIER) {
        fail(parser, "expected function name");
        return NULL;
    }
    FlToken name = parser->current;
    advance(parser);
    if (!expect(parser, FL_TOK_LPAREN)) return NULL;
    FlFunction *function = allocate(parser, sizeof(*function));
    if (function == NULL) return NULL;
    function->name = token_text(parser, name);
    function->span = start.span;
    FlParameter **tail = &function->parameters;
    while (!parser->failed && parser->current.kind != FL_TOK_RPAREN) {
        if (parser->current.kind != FL_TOK_IDENTIFIER) {
            fail(parser, "expected parameter name");
            return NULL;
        }
        FlToken param_name = parser->current;
        advance(parser);
        if (!expect(parser, FL_TOK_COLON)) return NULL;
        FlParameter *parameter = allocate(parser, sizeof(*parameter));
        if (parameter == NULL) return NULL;
        parameter->name = token_text(parser, param_name);
        parameter->span = param_name.span;
        parameter->type = parse_type(parser);
        *tail = parameter;
        tail = &parameter->next;
        function->parameter_count++;
        if (!match(parser, FL_TOK_COMMA)) break;
    }
    if (!expect(parser, FL_TOK_RPAREN)) return NULL;
    function->return_type = FL_TYPE_VOID;
    if (match(parser, FL_TOK_ARROW)) function->return_type = parse_type(parser);
    function->body = parse_block(parser);
    return function->body == NULL ? NULL : function;
}

bool fl_parse_program(const char *source, size_t length, FlAstArena *arena,
                      FlProgram *program, FlParseError *error) {
    Parser parser = {.source = source, .arena = arena, .error = error};
    fl_lexer_init(&parser.lexer, source, length);
    advance(&parser);
    while (!parser.failed && parser.current.kind != FL_TOK_EOF) {
        if (parser.current.kind == FL_TOK_FN) {
            FlFunction *function = parse_function(&parser);
            if (function == NULL) break;
            if (program->last_function == NULL) program->functions = function;
            else program->last_function->next = function;
            program->last_function = function;
        } else if (parser.current.kind == FL_TOK_MAIN) {
            if (program->main_block != NULL) {
                fail(&parser, "program has more than one main block");
                break;
            }
            advance(&parser);
            program->main_block = parse_block(&parser);
        } else {
            fail(&parser, "expected a function declaration or main block");
        }
    }
    if (!parser.failed && program->main_block == NULL) fail(&parser, "program is missing a main block");
    return !parser.failed;
}
