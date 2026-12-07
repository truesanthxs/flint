# FLINT roadmap

## Implemented in the current 0.2.0 compiler

- Tokenization with source locations.
- Recursive-descent statement parsing and precedence-based expression parsing.
- Arena-owned AST and primitive type module.
- Lexical variable/function resolution, inference, and checks for types, returns, mutability, calls, and loop control.
- Typed stack IR with labels and branches.
- Integer constant folding.
- Linux x86-64 NASM output, ELF assembly/linking, and CLI commands.
- Native tests for variables, strings, arithmetic, functions, recursion, conditionals, and loops.

## Known gaps

- Only `i32`, `i64`, `bool`, and `string` are supported by the backend. Floats, chars, unsigned/narrow integers, arrays, and structs are rejected or not parsed.
- Functions support at most six arguments; stack-passed arguments are not implemented.
- Return type inference, function values, closures, external calls, and multiple source files are not implemented.
- There is no dedicated runtime library; output links to the host C runtime's `printf`.
- Diagnostics stop at the first error and there is no parser recovery.
- Optimization currently folds safe integer constant operations; there are no control-flow optimization passes.

## Next steps

1. Add AST/IR validators and richer stage diagnostics.
2. Improve integer overflow and divide-by-zero behavior documentation and checks.
3. Add a small platform runtime to remove the `printf` dependency.
4. Add stack-passed function arguments and more backend regression tests.
5. Add arrays and structures only after their ownership and layout rules are specified.
6. Plan module and multi-file compilation.
