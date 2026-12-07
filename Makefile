CC ?= cc
CFLAGS ?= -std=c11 -Wall -Wextra -Wpedantic -Werror -Icompiler/include

.PHONY: all check test clean install check-tools

all: build/flint build/lexer_test build/parser_test build/semantic_test build/ir_test build/types_test

build:
	mkdir -p build

build/lexer_test: compiler/src/lexer.c tests/lexer/lexer_test.c compiler/include/lexer.h | build
	$(CC) $(CFLAGS) compiler/src/lexer.c tests/lexer/lexer_test.c -o $@

build/flint: compiler/src/main.c compiler/src/lexer.c compiler/src/ast.c compiler/src/types.c compiler/src/parser.c compiler/src/semantic.c compiler/src/ir.c compiler/src/optimizer.c compiler/src/codegen_x86_64.c $(wildcard compiler/include/*.h) | build
	$(CC) $(CFLAGS) compiler/src/main.c compiler/src/lexer.c compiler/src/ast.c compiler/src/types.c compiler/src/parser.c compiler/src/semantic.c compiler/src/ir.c compiler/src/optimizer.c compiler/src/codegen_x86_64.c -o $@

build/parser_test: compiler/src/parser.c compiler/src/ast.c compiler/src/lexer.c tests/parser/parser_test.c compiler/include/parser.h compiler/include/ast.h | build
	$(CC) $(CFLAGS) compiler/src/parser.c compiler/src/ast.c compiler/src/lexer.c tests/parser/parser_test.c -o $@

build/semantic_test: compiler/src/semantic.c compiler/src/types.c compiler/src/parser.c compiler/src/ast.c compiler/src/lexer.c tests/semantic/semantic_test.c compiler/include/semantic.h | build
	$(CC) $(CFLAGS) compiler/src/semantic.c compiler/src/types.c compiler/src/parser.c compiler/src/ast.c compiler/src/lexer.c tests/semantic/semantic_test.c -o $@

build/ir_test: compiler/src/optimizer.c compiler/src/ir.c compiler/src/semantic.c compiler/src/types.c compiler/src/parser.c compiler/src/ast.c compiler/src/lexer.c tests/ir/optimizer_test.c compiler/include/ir.h | build
	$(CC) $(CFLAGS) compiler/src/optimizer.c compiler/src/ir.c compiler/src/semantic.c compiler/src/types.c compiler/src/parser.c compiler/src/ast.c compiler/src/lexer.c tests/ir/optimizer_test.c -o $@

build/types_test: compiler/src/types.c tests/types/types_test.c compiler/include/type.h | build
	$(CC) $(CFLAGS) compiler/src/types.c tests/types/types_test.c -o $@

check-tools:
	@command -v nasm >/dev/null || { echo "nasm is required to build FLINT executables" >&2; exit 1; }
	@command -v gcc >/dev/null || { echo "gcc is required to link FLINT executables" >&2; exit 1; }

test: check-tools build/flint build/lexer_test build/parser_test build/semantic_test build/ir_test build/types_test
	./build/lexer_test
	./build/parser_test
	./build/semantic_test
	./build/ir_test
	./build/types_test
	sh tests/integration/run.sh

check: test

install: build/flint
	install -Dm755 build/flint "$(DESTDIR)/usr/local/bin/flint"

clean:
	rm -rf build
