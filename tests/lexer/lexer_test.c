#include "lexer.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static FlToken next(FlLexer *lexer, FlTokenKind expected) {
    FlToken got = fl_lexer_next(lexer);
    if (got.kind != expected) {
        fprintf(stderr, "expected %s, got %s at %u:%u\n",
                fl_token_name(expected), fl_token_name(got.kind),
                got.span.line, got.span.column);
        assert(got.kind == expected);
    }
    return got;
}

static void test_keywords_and_identifiers(void) {
    const char source[] = "fn main let var return if else while loop in break continue true false fnx";
    const FlTokenKind expected[] = {
        FL_TOK_FN, FL_TOK_MAIN, FL_TOK_LET, FL_TOK_VAR, FL_TOK_RETURN, FL_TOK_IF,
        FL_TOK_ELSE, FL_TOK_WHILE, FL_TOK_LOOP, FL_TOK_IN, FL_TOK_BREAK,
        FL_TOK_CONTINUE, FL_TOK_TRUE, FL_TOK_FALSE, FL_TOK_IDENTIFIER, FL_TOK_EOF
    };
    FlLexer lexer;
    fl_lexer_init(&lexer, source, strlen(source));
    for (size_t i = 0; i < sizeof(expected) / sizeof(expected[0]); ++i)
        next(&lexer, expected[i]);
}

static void test_literals_and_range(void) {
    const char source[] = "42 3.14 0..10 \"hi\\\"!\" 'x'";
    FlLexer lexer;
    fl_lexer_init(&lexer, source, strlen(source));
    FlToken integer = next(&lexer, FL_TOK_INTEGER);
    assert(integer.span.length == 2);
    next(&lexer, FL_TOK_FLOAT);
    next(&lexer, FL_TOK_INTEGER);
    next(&lexer, FL_TOK_DOT_DOT);
    next(&lexer, FL_TOK_INTEGER);
    next(&lexer, FL_TOK_STRING);
    next(&lexer, FL_TOK_CHARACTER);
    next(&lexer, FL_TOK_EOF);
}

static void test_positions_comments_and_operators(void) {
    const char source[] = "// skip\nlet x: i32 = 1 <= 2 && 3 != 4 -> 5;";
    FlLexer lexer;
    fl_lexer_init(&lexer, source, strlen(source));
    FlToken let = next(&lexer, FL_TOK_LET);
    assert(let.span.line == 2 && let.span.column == 1);
    next(&lexer, FL_TOK_IDENTIFIER);
    next(&lexer, FL_TOK_COLON);
    next(&lexer, FL_TOK_IDENTIFIER);
    next(&lexer, FL_TOK_EQUAL);
    next(&lexer, FL_TOK_INTEGER);
    next(&lexer, FL_TOK_LESS_EQUAL);
    next(&lexer, FL_TOK_INTEGER);
    next(&lexer, FL_TOK_AND_AND);
    next(&lexer, FL_TOK_INTEGER);
    next(&lexer, FL_TOK_BANG_EQUAL);
    next(&lexer, FL_TOK_INTEGER);
    next(&lexer, FL_TOK_ARROW);
    next(&lexer, FL_TOK_INTEGER);
    next(&lexer, FL_TOK_SEMICOLON);
    next(&lexer, FL_TOK_EOF);
}

static void test_invalid_input(void) {
    const char source[] = "@ \"unfinished";
    FlLexer lexer;
    fl_lexer_init(&lexer, source, strlen(source));
    next(&lexer, FL_TOK_ERROR);
    FlToken bad_string = next(&lexer, FL_TOK_ERROR);
    assert(bad_string.span.line == 1);
    next(&lexer, FL_TOK_EOF);
}

int main(void) {
    test_keywords_and_identifiers();
    test_literals_and_range();
    test_positions_comments_and_operators();
    test_invalid_input();
    puts("lexer tests passed");
    return 0;
}
