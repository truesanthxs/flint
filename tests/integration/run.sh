#!/bin/sh
set -eu
compiler=./build/flint
tmpdir=$(mktemp -d)
trap 'rm -rf "$tmpdir"' EXIT HUP INT TERM

"$compiler" build examples/hello.fl -o "$tmpdir/hello"
[ "$("$tmpdir/hello")" = "Hello, world!" ]

"$compiler" build examples/variables.fl -o "$tmpdir/variables"
[ "$("$tmpdir/variables")" = "43" ]

"$compiler" check examples/hello.fl >/dev/null
"$compiler" emit-asm examples/hello.fl >"$tmpdir/hello.asm"
grep -q 'global main' "$tmpdir/hello.asm"
if "$compiler" check tests/integration/undefined.fl >/dev/null 2>&1; then
    echo "expected undefined identifier to fail" >&2
    exit 1
fi
echo "integration tests passed"
