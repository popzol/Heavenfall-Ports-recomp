#!/bin/sh
# Builds and runs the PC program's host tests (plain C++20, no framework; Windows only: WinHTTP, CNG, Windows' sockets):
# pc_release_test (GitHub's releases: the rules, the client and the download against a local server) and pc_home_test
# (Heavenfall's mod on the PC: installed.json, the update's plan, the swap, the save's copy, the flag files, --mount's
# update over the applier's synthetic fixtures), pc_builder_tools_test (the builder's tools: Zig on Windows, llvm-mingw under
# Wine) and zigcc_test.sh (zigcc.c's command line for either). All are built with the test hooks (MH4UHF_TEST_HOOKS).
# Usage: run_tests.sh [build folder] (default: $TMPDIR/pc_native_test). CC and CXX name the compilers (default gcc and
# g++: MSYS2's mingw64, or llvm-mingw's clang and clang++). The exit code is the number of tests that failed.
set -e
here=$(cd "$(dirname "$0")" && pwd)
shared="$here/../../../heavenfall/c"
jni="$here/../../../heavenfall/jni"
fixtures="$jni/test/fixtures"
build=${1:-${TMPDIR:-/tmp}/pc_native_test}
CC=${CC:-gcc}
CXX=${CXX:-g++}
mkdir -p "$build"

# Heavenfall's shared C: the JSON reader, and the applier with its layer (as heavenfall/jni/test/run_tests.sh builds them)
objects=""
for name in json sha256 romfs ncch dump blz patchset; do
    $CC -std=c99 -O1 -Wall -Wextra -Werror -I "$shared" -c "$shared/$name.c" -o "$build/$name.o"
    objects="$objects $build/$name.o"
done
$CC -std=c99 -O1 -w -I "$shared" -c "$shared/zlib_mini.c" -o "$build/zlib_mini.o"
$CC -std=gnu99 -O1 -Wall -Wextra -Werror -I "$shared" -I "$jni" -c "$jni/hf_core.c" -o "$build/hf_core.o"
objects="$objects $build/zlib_mini.o $build/hf_core.o"

# the editions table bundled in the program (pc.cmake makes the same header)
mkdir -p "$build/gen"
{
    printf '%s\n' "// Made from the app's editions.json (android/app/src/main/assets/heavenfall): not to be edited" '#pragma once'
    printf '%s' 'static const char kHfEditionsJson[] = R"hfjson('
    cat "$here/../../../android/app/src/main/assets/heavenfall/editions.json"
    printf '%s\n' ')hfjson";'
} > "$build/gen/pc_home_editions.h"

flags="-std=c++20 -O1 -Wall -Wextra -Werror -DMH4UHF_TEST_HOOKS -DNOMINMAX -DWIN32_LEAN_AND_MEAN -I $shared -I $jni -I $here/.."
flags="$flags -I $here/../.. -I $build/gen -I $here/stub -I $here/../../../mh4n/native/include"
libs="-lwinhttp -lbcrypt -lws2_32 -static"
$CXX $flags "$here/pc_release_test.cpp" "$here/../pc_release.cpp" $objects $libs -o "$build/pc_release_test"
if [ -f "$here/pc_home_test.cpp" ]; then
    # The snapshot's nested save paths need the same long-path support as the application.
    printf '1 24 "MH4U.manifest"\n' > "$build/pc_home.rc"
    windres -I "$here/.." "$build/pc_home.rc" "$build/pc_home_manifest.o"
    $CXX $flags "$build/pc_home_manifest.o" "$here/pc_home_test.cpp" "$here/../pc_home.cpp" "$here/../pc_release.cpp" $objects $libs -o "$build/pc_home_test"
fi

$CXX $flags "$here/pc_builder_tools_test.cpp" $libs -o "$build/pc_builder_tools_test"

failed=0
"$build/pc_builder_tools_test" || failed=$((failed + $?))
sh "$here/zigcc_test.sh" "$build" || failed=$((failed + $?))
"$build/pc_release_test" "$build/release_work" || failed=$((failed + $?))
if [ -f "$build/pc_home_test" ]; then
    "$build/pc_home_test" "$build/home_work" "$fixtures" || failed=$((failed + $?))
fi
exit $failed
