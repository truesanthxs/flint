CC ?= cc
CFLAGS ?= -std=c11 -Wall -Wextra -Wpedantic -Werror -Icompiler/include

.PHONY: all check test clean install

all: build/flint build/lexer_test

build:
	mkdir -p build

build/lexer_test: compiler/src/lexer.c tests/lexer/lexer_test.c compiler/include/lexer.h | build
	$(CC) $(CFLAGS) compiler/src/lexer.c tests/lexer/lexer_test.c -o $@

build/flint: compiler/src/main.c compiler/src/lexer.c compiler/include/lexer.h | build
	$(CC) $(CFLAGS) compiler/src/main.c compiler/src/lexer.c -o $@

test: build/flint build/lexer_test
	./build/lexer_test
	sh tests/integration/run.sh

check: test

install: build/flint
	install -Dm755 build/flint "$(DESTDIR)/usr/local/bin/flint"

clean:
	rm -rf build
