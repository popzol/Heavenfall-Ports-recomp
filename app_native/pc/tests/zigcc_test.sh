#!/bin/sh
# Host test of zigcc.c's command line (B490): built with the test hook, MH4U_ZIGCC_PRINT=1 prints what it would run. Zig's `zig cc`
# with the target when MH4U_ZIG names a Zig; under Wine, MH4U_CLANG names llvm-mingw's clang and it runs that with the same
# arguments, no `cc` and no `-target`, still with -fno-sanitize=undefined -g0, and -lm left out in both.
# Usage: zigcc_test.sh <build folder> (CC names the compiler). The exit code is the number of checks that failed.
set -e
here=$(cd "$(dirname "$0")" && pwd)
build=${1:?build folder}
CC=${CC:-gcc}
mkdir -p "$build"
$CC -std=c99 -O1 -Wall -DUNICODE -D_UNICODE -DMH4UHF_TEST_HOOKS -municode -static "$here/../zigcc.c" -o "$build/zigcc_test.exe"
failed=0
check() {
    if [ "$2" != "$3" ]; then
        echo "FAIL: $1"
        echo "  wanted: $3"
        echo "  got:    $2"
        failed=$((failed + 1))
    fi
}
run() { env -u MH4U_ZIG -u MH4U_CLANG "$@" MH4U_ZIGCC_PRINT=1 "$build/zigcc_test.exe" -c a.c -lm -o a.o "-DX=a b" | tr -d '\r'; }
check "Zig (Windows)" "$(run MH4U_ZIG='C:\z\zig.exe')" \
    'C:\z\zig.exe cc -target x86_64-windows-gnu -fno-sanitize=undefined -g0 -c a.c -o a.o "-DX=a b"'
check "llvm-mingw (Wine)" "$(run MH4U_CLANG='C:\l\bin\x86_64-w64-mingw32-clang.exe')" \
    'C:\l\bin\x86_64-w64-mingw32-clang.exe -fno-sanitize=undefined -g0 -c a.c -o a.o "-DX=a b"'
check "both set: the clang" "$(run MH4U_ZIG='C:\z\zig.exe' MH4U_CLANG='C:\l\clang.exe')" \
    'C:\l\clang.exe -fno-sanitize=undefined -g0 -c a.c -o a.o "-DX=a b"'
[ $failed -eq 0 ] && echo "zigcc_test: all passed" || echo "zigcc_test: $failed FAILED"
exit $failed
