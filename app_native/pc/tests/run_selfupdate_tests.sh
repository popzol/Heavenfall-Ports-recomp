#!/bin/sh
# Builds and runs the PC program's own update's host tests (pc_selfupdate_test: the update's path, the zip's rules, the
# journal and its undo, against a local server through the test hooks). Plain C++20, Windows only (WinHTTP, CNG, sockets).
# Usage: run_selfupdate_tests.sh [build folder] (default: $TMPDIR/pc_selfupdate_test). CC and CXX name the compilers
# (default gcc and g++: MSYS2's mingw64, or llvm-mingw's clang and clang++); SDL3 is the folder SDL 3.4.18 for Windows is
# installed in (scripts/build_pc.sh makes it: build/sdl3-win/out), for unzip.c and its DLL. The exit code is the number of
# checks that failed.
set -e
here=$(cd "$(dirname "$0")" && pwd)
shared="$here/../../../heavenfall/c"
build=${1:-${TMPDIR:-/tmp}/pc_selfupdate_test}
CC=${CC:-gcc}
CXX=${CXX:-g++}
: "${SDL3:?set SDL3 to the folder SDL 3.4.18 for Windows is installed in (build/sdl3-win/out)}"
mkdir -p "$build"
$CC -std=c99 -O1 -Wall -Wextra -Werror -I "$shared" -c "$shared/json.c" -o "$build/json.o"
$CC -std=gnu11 -O1 -w -I "$SDL3/include" -c "$here/../unzip.c" -o "$build/unzip.o"
$CXX -std=c++20 -O1 -Wall -Wextra -Werror -DMH4UHF_TEST_HOOKS -DNOMINMAX -DWIN32_LEAN_AND_MEAN -I "$shared" -I "$here/.." -I "$SDL3/include" \
    "$here/pc_selfupdate_test.cpp" "$here/../pc_selfupdate.cpp" "$here/../pc_release.cpp" "$build/json.o" "$build/unzip.o" \
    "$SDL3/lib/libSDL3.dll.a" -lwinhttp -lbcrypt -lws2_32 -static -o "$build/pc_selfupdate_test.exe"
cp "$SDL3/bin/SDL3.dll" "$build/"
"$build/pc_selfupdate_test.exe" "$build/work"
