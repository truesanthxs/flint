# Compiler architecture

## Pipeline

The planned flow is source loading → lexer → recursive-descent parser with Pratt expressions → AST → semantic analysis → target-independent IR → optimization → x86-64 NASM → `nasm -f elf64` → `ld` → ELF executable. Each stage should expose an API over explicit input/output structures and report source spans through a shared diagnostic interface.

The current implementation begins with the lexer. Parser and AST interfaces will be added when their first implementation is ready, rather than creating placeholder APIs that are not yet exercised.

## Native compilation strategy

The first executable will use Linux x86-64 System V ABI. FLINT functions use the same register argument order as the ABI for integer values (`rdi`, `rsi`, `rdx`, `rcx`, `r8`, `r9`), return integer values in `rax`, and preserve required callee-saved registers. The backend will align the stack before calls, keep locals in stack slots, and emit NASM Intel syntax. Initial output can use Linux syscalls for process exit and a tiny runtime routine for printing; no C compiler or LLVM participates in the language backend. GNU `ld` links the resulting ELF object.

Floating-point support, strings with managed lifetimes, and external C ABI interoperability require additional calling and runtime decisions before implementation.

## MVP boundary

The first end-to-end compiler should accept one file containing `main`, integer/bool expressions, local bindings, calls to built-in `print`, conditionals, and loops; validate types; lower to a small IR; and emit a working Linux ELF executable. Lexer/parser coverage precedes this milestone. Multi-file builds, optimization, closures, heap allocation, and broad standard-library support follow later.
