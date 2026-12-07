# FLINT language design

## Initial decisions

- Blocks use braces and statements are separated by newlines or semicolons. Newlines terminate statements except while parsing a continued expression; the first parser will require expression continuation to be syntactically unambiguous.
- `let` binds an immutable name and `var` a mutable name. Types may be written after `:`; inference is allowed only when an initializer provides a type.
- Functions are declared with `fn name(parameters) -> type { ... }`. `main { ... }` is the entry point and has no parameters in the first version.
- `if`/`else`, `while`, and `loop name in start..end` are statement forms. Ranges are half-open. `break` and `continue` are valid only inside loops.
- Integer literals initially infer as `i32` when representable; explicit suffixes and overflow rules are deferred. Strings are UTF-8 byte sequences; `char` is one Unicode scalar value.
- No implicit numeric conversions. `void` is a return type, never a variable type. `return` is explicit in the first version.

These are initial rules, kept deliberately conservative so the lexer, parser, and semantic analyzer can evolve without committing to advanced features.

## Decisions to revisit

- Should newlines always end a statement, or should statement boundaries require semicolons? The proposal uses newline termination with optional semicolons; parser implementation should settle exact continuation rules.
- Should `print` be a compiler intrinsic in the MVP or an ordinary function supplied by the runtime/standard library?
- What are the exact integer overflow, float literal, and escape-sequence rules? The initial lexer only recognizes decimal numeric spellings and quoted literals; semantic/runtime rules are still open.
- Should `main` be a special block form, or should it become an ordinary `fn main() -> i32` declaration? Special form follows the current examples but limits consistency.
- How should string storage and ownership work before strings can safely cross function boundaries? Static literals can be supported first without deciding heap ownership.

## Initial grammar (EBNF)

```ebnf
program       = { function | main_block } ;
function      = "fn" identifier "(" [ parameters ] ")" [ "->" type ] block ;
main_block    = "main" block ;
parameters    = parameter { "," parameter } [ "," ] ;
parameter     = identifier ":" type ;
type          = identifier ;
block         = "{" { statement } "}" ;
statement     = declaration | assignment | return_stmt | if_stmt
              | while_stmt | range_loop | break_stmt | continue_stmt
              | expression ;
declaration   = ("let" | "var") identifier [ ":" type ] "=" expression ;
assignment    = identifier "=" expression ;
return_stmt   = "return" [ expression ] ;
if_stmt       = "if" expression block [ "else" (block | if_stmt) ] ;
while_stmt    = "while" expression block ;
range_loop    = "loop" identifier "in" expression ".." expression block ;
break_stmt    = "break" ;
continue_stmt = "continue" ;
expression    = Pratt expression; (* precedence below *)
```

Expression precedence, low to high: `||`, `&&`, `== !=`, `< <= > >=`, `+ -`, `* / %`, unary `! -`, then calls and parenthesized/primary expressions. Binary operators are left-associative. Primaries are integer, float, string, character, boolean, identifier, and parenthesized expressions. Comments start with `//` and continue to the end of the line.

## Initial AST shape

- `Program`: ordered function declarations and at most one main block.
- `Function`: name, typed parameters, optional result type (defaults to `void`), body, source span.
- `Block`: ordered statements and source span.
- `Stmt`: declaration (name, mutability, optional annotation, initializer), assignment, return, if, while, range loop, break, continue, expression statement.
- `Expr`: integer/float/string/char/bool literal, name, unary, binary, call; each expression carries a source span and a semantic type slot populated later.
- `Type`: built-in type tag initially, with a path to named/compound types later.

AST nodes own their children. A program arena will own allocated nodes and interned source-independent strings; source text and diagnostics remain owned by the compilation context. This avoids scattered ownership rules and makes cleanup straightforward.
