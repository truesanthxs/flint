# Contributing to FLINT

## Development setup

Install a C11 compiler (GCC is used in CI), Make, NASM, and GNU binutils. Build with `make` and run the complete local suite with `make test`.

## Repository layout

- `compiler/include`: public interfaces shared between stages.
- `compiler/src`: CLI driver and lexer, AST ownership, parser, semantic analysis, IR lowering, and x86-64 backend.
- `examples`: user-facing FLINT programs compiled by integration tests.
- `tests/lexer`, `tests/parser`, `tests/semantic`: unit tests by compiler stage.
- `tests/integration`: programs compiled and executed as native binaries.
- `docs`: language decisions, architecture, and roadmap.

## C conventions and memory

Use C11, four spaces in C source, descriptive names, and the warning-clean flags in the Makefile. Public interfaces belong in headers; implementation helpers should remain `static`. Handle allocation and file/process failures explicitly.

AST nodes and their copied names/string values are owned by `FlAstArena`. The driver creates one arena for a compilation and destroys it after every exit path. Do not retain AST pointers beyond that lifetime. IR currently uses the same arena and has the same lifetime.

## Adding a language feature

1. Add tokens only if the lexer needs new spelling, and add lexer coverage.
2. Extend AST nodes and parser productions; keep parser logic separate from code generation.
3. Add semantic checks and assign expression types before lowering.
4. Add IR operations, then implement their x86-64 behavior.
5. Add unit tests for the new stage behavior and a `.fl` integration program that checks actual output or a clear rejection.
6. Update the language docs and limitations so they describe what the compiler actually accepts.

Keep `make clean && make test` passing. Do not mark syntax as supported if it only parses; it must be type-checked and work or fail clearly in the generated executable path.
