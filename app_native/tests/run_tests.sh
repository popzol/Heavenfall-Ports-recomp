#!/bin/sh
# Builds and runs the app's host tests (plain C++17, no framework): the pure parts of the settings panel that
# settings_find.inc uses (options_logic.h). Usage: run_tests.sh [build folder] (default: $TMPDIR/app_native_test).
# Needs g++; the exit code is the number of checks that failed.
set -e
here=$(cd "$(dirname "$0")" && pwd)
build=${1:-${TMPDIR:-/tmp}/app_native_test}
mkdir -p "$build"
for test in "$here"/*_test.cpp; do
    name=$(basename "$test" .cpp)
    g++ -std=c++17 -O1 -Wall -Wextra -Werror "-DSETTINGS_PANEL_CPP=\"$here/../settings_panel.cpp\"" -I "$here/../../mh4n/native/include" \
        "$test" -o "$build/$name"
    "$build/$name"
done
