# Compiler architecture

The compiler is a staged C11 program. Stage interfaces live in `compiler/include`; their implementations live in `compiler/src`.

```text
source → lexer → parser/AST → semantic analysis → typed IR → x86-64 NASM → ELF object → linker
```

## Front end

`lexer.c` turns source bytes into tokens with byte offsets, line numbers, and columns. `parser.c` uses recursive descent for declarations and statements and a precedence parser for expressions. It allocates nodes and owned strings in `FlAstArena`; destroying the arena frees all AST memory in one operation. The parser does not emit machine code.

`types.c` defines primitive type names and backend support predicates. `semantic.c` walks the AST with per-function symbol state and nested lexical scopes. It resolves variable and function names, annotates expressions with `FlType`, validates mutability, call signatures, returns, loop control, and conditions. Unsupported backend types are rejected explicitly.

## IR

`ir.c` lowers typed AST expressions and statements into a linear, stack-based instruction sequence for each function. The IR represents constants, local loads/stores, arithmetic and comparisons, calls, labels, branches, loops, print, and returns. Local slots and labels are assigned during lowering. `optimizer.c` folds safe integer constant expressions while preserving IR stack effects. The x86 backend consumes only this IR, keeping parsing and source syntax out of the backend.

## x86-64 backend

`codegen_x86_64.c` emits NASM Intel syntax for Linux x86-64. Locals use frame-pointer-relative slots. Function integer arguments use System V AMD64 registers `rdi`, `rsi`, `rdx`, `rcx`, `r8`, and `r9`; results use `rax`. Calls align the stack to 16 bytes. NASM assembles with `-f elf64`; GCC is used only as the system link driver, not as the FLINT source backend. The initial output helper uses libc `printf`, so the resulting executable requires the system C runtime.

## Driver

`main.c` owns CLI parsing, source loading, diagnostics, stage orchestration, temporary assembly/object files, and subprocess management. `check` stops after semantic analysis. `emit-asm` writes NASM to standard output. `build` leaves the output executable beside the input file by default; `run` builds and executes it.

## Current target limits

The current backend supports integer values (`i32`, `i64`), booleans, and UTF-8 string literals. Function calls support up to six arguments. Floats, chars, arrays, structs, external functions, and multiple source files are not implemented. The compiler does not yet perform optimization passes.
