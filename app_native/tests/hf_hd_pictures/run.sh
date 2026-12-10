#!/bin/sh
# Builds and runs the host tests of hf_hd_pictures (the mod's own HD pictures written into the player's texture packs
# after the program or the app updated the mod itself; app_native/hf_hd_pictures.h): the module with Heavenfall's JSON
# reader (heavenfall/c/json.c) and LodePNG (mh4n/native/third_party/png), as the PC program and libmain.so link them.
# Usage: run.sh [build folder] (default: $TMPDIR/hf_hd_pictures_test). CC and CXX name the compilers (default gcc and
# g++, or llvm-mingw's clang and clang++). The exit code is the number of checks that failed.
set -e
here=$(cd "$(dirname "$0")" && pwd)
app="$here/../.."
json="$app/../heavenfall/c"
png="$app/../mh4n/native/third_party/png"
build=${1:-${TMPDIR:-/tmp}/hf_hd_pictures_test}
CC=${CC:-gcc}
CXX=${CXX:-g++}
static=""
case "$(uname -s)" in MINGW*|MSYS*|CYGWIN*) static="-static" ;; esac
mkdir -p "$build"
$CC -std=c99 -O1 -Wall -Wextra -Werror -I "$json" -c "$json/json.c" -o "$build/json.o"
$CXX -std=c++20 -O1 -w -I "$png" -c "$png/lodepng.cpp" -o "$build/lodepng.o"
$CXX -std=c++20 -O1 -Wall -Wextra -Werror -I "$app" -I "$json" -I "$png" "$here/hf_hd_pictures_test.cpp" \
    "$app/hf_hd_pictures.cpp" "$build/json.o" "$build/lodepng.o" $static -o "$build/hf_hd_pictures_test"
"$build/hf_hd_pictures_test" "$build/work"
