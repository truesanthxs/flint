# Changelog

## 0.2.0 — compiler reengineering

- Replaced the compact prototype driver with separate parser, AST arena, semantic analysis, typed IR, and x86-64 NASM backend modules.
- Added function calls and recursion, integer/bool/string output, conditionals, while and range loops, and loop control.
- Added lexer, parser, semantic, and native executable integration tests.
- Reworked CLI diagnostics and documented the current backend limits.
