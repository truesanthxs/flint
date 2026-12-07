#!/bin/sh
set -eu
compiler=./build/flint
tmpdir=$(mktemp -d)
trap 'rm -rf "$tmpdir"' EXIT HUP INT TERM

"$compiler" build examples/hello.fl -o "$tmpdir/hello"
[ "$("$tmpdir/hello")" = "Hello, world!" ]

"$compiler" build examples/variables.fl -o "$tmpdir/variables"
[ "$("$tmpdir/variables")" = "7
43" ]

"$compiler" build examples/functions.fl -o "$tmpdir/functions"
[ "$("$tmpdir/functions")" = "function call
42" ]

"$compiler" build examples/recursion.fl -o "$tmpdir/recursion"
[ "$("$tmpdir/recursion")" = "720" ]

"$compiler" build examples/types.fl -o "$tmpdir/types"
[ "$("$tmpdir/types")" = "4000000002
-2147483648
-2147483648" ]

"$compiler" build examples/conditionals.fl -o "$tmpdir/conditionals"
[ "$("$tmpdir/conditionals")" = "Minor
true" ]

"$compiler" build examples/strings.fl -o "$tmpdir/strings"
[ "$("$tmpdir/strings")" = "Hello,
FLINT!
true" ]

"$compiler" build examples/loops.fl -o "$tmpdir/loops"
[ "$("$tmpdir/loops")" = "0
1
2
3
0
1
2
0
2
0
2" ]

"$compiler" check examples/hello.fl >/dev/null
"$compiler" emit-asm examples/hello.fl >"$tmpdir/hello.asm"
grep -q 'global main' "$tmpdir/hello.asm"
if "$compiler" check tests/integration/undefined.fl >/dev/null 2>&1; then
    echo "expected undefined identifier to fail" >&2
    exit 1
fi
for invalid in type_mismatch immutable_assignment bad_arguments unsupported_float missing_return; do
    if "$compiler" check "tests/integration/$invalid.fl" >/dev/null 2>&1; then
        echo "expected $invalid.fl to fail semantic checking" >&2
        exit 1
    fi
done
echo "integration tests passed"
