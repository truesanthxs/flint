# FLINT

FLINT is an experimental statically typed language with a compiler written in C11. It compiles `.fl` programs through its own parser, semantic analyzer, typed intermediate representation, and x86-64 NASM backend to Linux ELF executables.

## Quick start

Requirements: GCC, Make, NASM, and GNU binutils.

```sh
make
make test
./build/flint build examples/hello.fl
./examples/hello
```

To compile and immediately run another program:

```sh
./build/flint run examples/functions.fl
```

`make install` installs `flint` to `/usr/local/bin`; use `sudo make install` if needed. Package builders can set `DESTDIR`.

## Language sample

```flint
fn add(a: i32, b: i32) -> i32 {
    return a + b
}

main {
    let message = "answer:"
    var result = add(20, 22)
    print(message)
    print(result)
}
```

## Implemented in this version

- Immutable `let` and mutable `var` bindings with nested lexical scopes.
- Integer inference and `i32`/`i64` annotations.
- Boolean and string values; integer, bool, and string output.
- User functions, up to six arguments, return types, recursion, and type-checked calls.
- Arithmetic, comparisons, `&&`, `||`, and unary `!`/`-` with precedence.
- `if`/`else`, `while`, half-open `loop index in start..end`, `break`, and `continue`.
- Source-located syntax and semantic diagnostics.
- `build`, `run`, `check`, `emit-asm`, `version`, and `help` commands.

The backend currently implements integer, boolean, and string values. Floating point, chars, arrays, structs, external functions, more than six function arguments, and multiple source files are unsupported and rejected or not yet parsed. The linked executable uses the host C runtime for `printf`.

## Documentation and development

- [Language design and grammar](docs/language-design.md)
- [Compiler architecture](docs/compiler-architecture.md)
- [Roadmap](docs/roadmap.md)
- [Contributing](CONTRIBUTING.md)

Run `make test` to run lexer, parser, semantic, and native integration checks. The CI workflow installs the native tools and runs the same build and test targets.

## Status and license

FLINT 0.2.0 is an actively developing compiler, not a stable language release. See the [roadmap](docs/roadmap.md) for known gaps. The project uses the MIT License; fill in the copyright holder before publishing a distribution.
