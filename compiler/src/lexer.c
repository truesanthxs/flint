#include "lexer.h"

#include <stdbool.h>

static char peek(const FlLexer *lexer, size_t ahead) {
    size_t at = lexer->offset + ahead;
    return at < lexer->length ? lexer->source[at] : '\0';
}

static char advance(FlLexer *lexer) {
    char c = peek(lexer, 0);
    if (c == '\0') return c;
    lexer->offset++;
    if (c == '\n') {
        lexer->line++;
        lexer->column = 1;
    } else {
        lexer->column++;
    }
    return c;
}

static bool is_alpha(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}

static bool is_digit(char c) { return c >= '0' && c <= '9'; }
static bool is_alnum(char c) { return is_alpha(c) || is_digit(c); }

static FlToken token(FlLexer *lexer, FlTokenKind kind, size_t start,
                     unsigned line, unsigned column) {
    FlToken result = {kind, {start, lexer->offset - start, line, column}};
    return result;
}

static FlTokenKind keyword(const char *text, size_t length) {
#define KW(word, kind) if (length == sizeof(word) - 1 && text[0] == word[0]) { \
    size_t i; for (i = 1; i < length && text[i] == word[i]; ++i) {} \
    if (i == length) return kind; }
    KW("true", FL_TOK_TRUE)
    KW("false", FL_TOK_FALSE)
    KW("fn", FL_TOK_FN)
    KW("main", FL_TOK_MAIN)
    KW("let", FL_TOK_LET)
    KW("var", FL_TOK_VAR)
    KW("return", FL_TOK_RETURN)
    KW("if", FL_TOK_IF)
    KW("else", FL_TOK_ELSE)
    KW("while", FL_TOK_WHILE)
    KW("loop", FL_TOK_LOOP)
    KW("in", FL_TOK_IN)
    KW("break", FL_TOK_BREAK)
    KW("continue", FL_TOK_CONTINUE)
#undef KW
    return FL_TOK_IDENTIFIER;
}

void fl_lexer_init(FlLexer *lexer, const char *source, size_t length) {
    lexer->source = source;
    lexer->length = length;
    lexer->offset = 0;
    lexer->line = 1;
    lexer->column = 1;
}

FlToken fl_lexer_next(FlLexer *lexer) {
    while (true) {
        char c = peek(lexer, 0);
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
            advance(lexer);
        } else if (c == '/' && peek(lexer, 1) == '/') {
            while (peek(lexer, 0) != '\0' && peek(lexer, 0) != '\n') advance(lexer);
        } else {
            break;
        }
    }

    size_t start = lexer->offset;
    unsigned line = lexer->line, column = lexer->column;
    char c = advance(lexer);
    if (c == '\0') return token(lexer, FL_TOK_EOF, start, line, column);

    if (is_alpha(c)) {
        while (is_alnum(peek(lexer, 0))) advance(lexer);
        return token(lexer, keyword(lexer->source + start, lexer->offset - start), start, line, column);
    }
    if (is_digit(c)) {
        while (is_digit(peek(lexer, 0))) advance(lexer);
        FlTokenKind kind = FL_TOK_INTEGER;
        if (peek(lexer, 0) == '.' && peek(lexer, 1) != '.' && is_digit(peek(lexer, 1))) {
            kind = FL_TOK_FLOAT;
            advance(lexer);
            while (is_digit(peek(lexer, 0))) advance(lexer);
        }
        return token(lexer, kind, start, line, column);
    }
    if (c == '"' || c == '\'') {
        char quote = c;
        bool escaped = false;
        while (peek(lexer, 0) != '\0' && peek(lexer, 0) != '\n') {
            c = advance(lexer);
            if (!escaped && c == quote)
                return token(lexer, quote == '"' ? FL_TOK_STRING : FL_TOK_CHARACTER,
                             start, line, column);
            if (!escaped && c == '\\') escaped = true;
            else escaped = false;
        }
        return token(lexer, FL_TOK_ERROR, start, line, column);
    }

#define SINGLE(ch, kind) case ch: return token(lexer, kind, start, line, column)
    switch (c) {
        SINGLE('(', FL_TOK_LPAREN); SINGLE(')', FL_TOK_RPAREN);
        SINGLE('{', FL_TOK_LBRACE); SINGLE('}', FL_TOK_RBRACE);
        SINGLE(':', FL_TOK_COLON); SINGLE(',', FL_TOK_COMMA);
        SINGLE(';', FL_TOK_SEMICOLON); SINGLE('+', FL_TOK_PLUS);
        SINGLE('*', FL_TOK_STAR); SINGLE('/', FL_TOK_SLASH);
        SINGLE('%', FL_TOK_PERCENT);
        case '.': if (peek(lexer, 0) == '.') { advance(lexer); return token(lexer, FL_TOK_DOT_DOT, start, line, column); } break;
        case '-': if (peek(lexer, 0) == '>') { advance(lexer); return token(lexer, FL_TOK_ARROW, start, line, column); } return token(lexer, FL_TOK_MINUS, start, line, column);
        case '!': if (peek(lexer, 0) == '=') { advance(lexer); return token(lexer, FL_TOK_BANG_EQUAL, start, line, column); } return token(lexer, FL_TOK_BANG, start, line, column);
        case '=': if (peek(lexer, 0) == '=') { advance(lexer); return token(lexer, FL_TOK_EQUAL_EQUAL, start, line, column); } return token(lexer, FL_TOK_EQUAL, start, line, column);
        case '<': if (peek(lexer, 0) == '=') { advance(lexer); return token(lexer, FL_TOK_LESS_EQUAL, start, line, column); } return token(lexer, FL_TOK_LESS, start, line, column);
        case '>': if (peek(lexer, 0) == '=') { advance(lexer); return token(lexer, FL_TOK_GREATER_EQUAL, start, line, column); } return token(lexer, FL_TOK_GREATER, start, line, column);
        case '&': if (peek(lexer, 0) == '&') { advance(lexer); return token(lexer, FL_TOK_AND_AND, start, line, column); } break;
        case '|': if (peek(lexer, 0) == '|') { advance(lexer); return token(lexer, FL_TOK_OR_OR, start, line, column); } break;
        default: break;
    }
#undef SINGLE
    return token(lexer, FL_TOK_ERROR, start, line, column);
}

const char *fl_token_name(FlTokenKind kind) {
    static const char *const names[] = {
        "end of file", "invalid token", "identifier", "integer", "float", "string",
        "character", "true", "false", "fn", "main", "let", "var", "return",
        "if", "else", "while", "loop", "in", "break", "continue", "(", ")",
        "{", "}", ":", ",", ";", "..", "->", "+", "-", "*", "/", "%", "!",
        "!=", "=", "==", "<", "<=", ">", ">=", "&&", "||"
    };
    size_t count = sizeof(names) / sizeof(names[0]);
    return (unsigned)kind < count ? names[kind] : "unknown token";
}
