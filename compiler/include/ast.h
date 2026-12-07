#ifndef FLINT_AST_H
#define FLINT_AST_H

#include "lexer.h"
#include "type.h"
#include <stddef.h>

typedef enum {
    FL_EXPR_INTEGER, FL_EXPR_STRING, FL_EXPR_BOOLEAN, FL_EXPR_NAME,
    FL_EXPR_UNARY, FL_EXPR_BINARY, FL_EXPR_CALL
} FlExprKind;

typedef enum {
    FL_STMT_LET, FL_STMT_ASSIGN, FL_STMT_PRINT, FL_STMT_RETURN,
    FL_STMT_IF, FL_STMT_WHILE, FL_STMT_RANGE, FL_STMT_BREAK,
    FL_STMT_CONTINUE, FL_STMT_EXPRESSION, FL_STMT_BLOCK
} FlStmtKind;

typedef struct FlExpr FlExpr;
typedef struct FlStmt FlStmt;
typedef struct FlBlock FlBlock;
typedef struct FlFunction FlFunction;
typedef struct FlParameter FlParameter;
typedef struct FlExprList FlExprList;

struct FlExprList {
    FlExpr *expression;
    FlExprList *next;
};

struct FlExpr {
    FlExprKind kind;
    FlSpan span;
    FlType type;
    union {
        long long integer;
        char *string;
        int boolean;
        char *name;
        struct { FlTokenKind op; FlExpr *operand; } unary;
        struct { FlTokenKind op; FlExpr *left; FlExpr *right; } binary;
        struct { char *name; FlExprList *arguments; size_t argument_count; } call;
    } as;
};

struct FlStmt {
    FlStmtKind kind;
    FlSpan span;
    FlStmt *next;
    union {
        struct { char *name; int mutable; FlType annotation; FlExpr *initializer; } binding;
        struct { char *name; FlExpr *value; } assignment;
        FlExpr *print_value;
        FlExpr *return_value;
        struct { FlExpr *condition; FlBlock *then_block; FlBlock *else_block; } conditional;
        struct { FlExpr *condition; FlBlock *body; } while_loop;
        struct { char *name; FlExpr *start; FlExpr *end; FlBlock *body; } range_loop;
        FlExpr *expression;
        FlBlock *block;
    } as;
};

struct FlBlock { FlStmt *first; FlStmt *last; FlSpan span; };
struct FlParameter { char *name; FlType type; FlSpan span; FlParameter *next; };
struct FlFunction {
    char *name;
    FlParameter *parameters;
    size_t parameter_count;
    FlType return_type;
    FlBlock *body;
    FlSpan span;
    FlFunction *next;
};

typedef struct {
    FlFunction *functions;
    FlFunction *last_function;
    FlBlock *main_block;
    FlSpan span;
} FlProgram;

typedef struct FlAstArena FlAstArena;

FlAstArena *fl_ast_arena_create(void);
void fl_ast_arena_destroy(FlAstArena *arena);
void *fl_ast_alloc(FlAstArena *arena, size_t size);
char *fl_ast_copy_text(FlAstArena *arena, const char *text, size_t length);
const char *fl_type_name(FlType type);

#endif
