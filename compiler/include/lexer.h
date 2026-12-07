#ifndef FLINT_LEXER_H
#define FLINT_LEXER_H

#include <stddef.h>

typedef struct {
    size_t offset;
    size_t length;
    unsigned line;
    unsigned column;
} FlSpan;

typedef enum {
    FL_TOK_EOF,
    FL_TOK_ERROR,
    FL_TOK_IDENTIFIER,
    FL_TOK_INTEGER,
    FL_TOK_FLOAT,
    FL_TOK_STRING,
    FL_TOK_CHARACTER,
    FL_TOK_TRUE,
    FL_TOK_FALSE,
    FL_TOK_FN,
    FL_TOK_MAIN,
    FL_TOK_LET,
    FL_TOK_VAR,
    FL_TOK_RETURN,
    FL_TOK_IF,
    FL_TOK_ELSE,
    FL_TOK_WHILE,
    FL_TOK_LOOP,
    FL_TOK_IN,
    FL_TOK_BREAK,
    FL_TOK_CONTINUE,
    FL_TOK_LPAREN,
    FL_TOK_RPAREN,
    FL_TOK_LBRACE,
    FL_TOK_RBRACE,
    FL_TOK_COLON,
    FL_TOK_COMMA,
    FL_TOK_SEMICOLON,
    FL_TOK_DOT_DOT,
    FL_TOK_ARROW,
    FL_TOK_PLUS,
    FL_TOK_MINUS,
    FL_TOK_STAR,
    FL_TOK_SLASH,
    FL_TOK_PERCENT,
    FL_TOK_BANG,
    FL_TOK_BANG_EQUAL,
    FL_TOK_EQUAL,
    FL_TOK_EQUAL_EQUAL,
    FL_TOK_LESS,
    FL_TOK_LESS_EQUAL,
    FL_TOK_GREATER,
    FL_TOK_GREATER_EQUAL,
    FL_TOK_AND_AND,
    FL_TOK_OR_OR
} FlTokenKind;

typedef struct {
    FlTokenKind kind;
    FlSpan span;
} FlToken;

typedef struct {
    const char *source;
    size_t length;
    size_t offset;
    unsigned line;
    unsigned column;
} FlLexer;

void fl_lexer_init(FlLexer *lexer, const char *source, size_t length);
FlToken fl_lexer_next(FlLexer *lexer);
const char *fl_token_name(FlTokenKind kind);

#endif
