# FLINT

FLINT is an experimental statically typed language with an independent C11 compiler and a custom NASM output path. Its first compiler slice targets Linux x86-64 ELF.

## Build and try it

Requirements: GCC, Make, NASM, and GNU binutils.

```sh
make
make test
./build/flint run examples/hello.fl
```

Or build a standalone executable:

```sh
./build/flint build examples/hello.fl -o hello
./hello
```

`make install` installs to `/usr/local/bin/flint` (use `sudo make install` if your account cannot write there; `DESTDIR` can stage package installs).

## Current working language slice

The compiler currently parses a `main { ... }` block, integer literals, `i32`/`i64` annotations, inferred integer bindings, mutable reassignment, arithmetic (`+ - * / %`), comparisons, and `print` for integer or string literals. It emits NASM, assembles ELF64 with NASM, and links through GCC's system linker driver. The executable uses libc `printf` for output.

```flint
main {
    let answer: i32 = 40 + 2
    var next = answer + 1
    print("The answer is:")
    print(next)
}
```

Commands: `build`, `run`, `check`, `emit-asm`, `version`, `help`. Use `-o path` with `build` or `run` to set the output executable.

## Limitations

This is an early, incomplete compiler slice, not the full v0.1.0 specification. Function declarations/calls, conditionals, loops, nested scopes, booleans as values, floating point, character values, and most integer widths are not implemented. String escapes are not decoded yet. Unsupported syntax is rejected. Semantic checking currently focuses on declaration and assignment rules; there is not yet a standalone AST, typed IR, or general function type checker.

## Development and docs

- [Language design and proposed grammar](docs/language-design.md)
- [Compiler pipeline and backend notes](docs/compiler-architecture.md)
- [Roadmap](docs/roadmap.md)

Run `make test` for lexer and native integration tests. Contributions should keep the strict C11 warning build clean and add tests for each supported language feature.
