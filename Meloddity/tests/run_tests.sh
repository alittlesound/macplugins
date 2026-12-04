#!/bin/sh
# Builds and runs the engine tests. Extra arguments go to the compiler (e.g. sanitizers).
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
OUT="${OUT:-build-tests}"
mkdir -p "$OUT"
c++ -std=c++17 -O2 -Wall -Wextra "$@" -I"$HERE/../engine" "$HERE/../engine/meloddity_engine.cpp" "$HERE/engine_test.cpp" -o "$OUT/engine_test"
"$OUT/engine_test"
