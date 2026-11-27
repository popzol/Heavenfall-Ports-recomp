#!/bin/sh
# Builds yield_test.cpp for the host (g++ -std=c++17, warnings as errors) and runs it; the exit code is the number of
# tests that failed. Usage: run_yield_test.sh [build folder] (default: $TMPDIR/yield_test)
set -e
here=$(cd "$(dirname "$0")" && pwd)
build=${1:-${TMPDIR:-/tmp}/yield_test}
mkdir -p "$build"
g++ -std=c++17 -O1 -Wall -Wextra -Werror "$here/yield_test.cpp" -o "$build/yield_test"
"$build/yield_test"
