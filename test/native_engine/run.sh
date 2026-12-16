#!/bin/bash
# Builds and runs the desktop tests for the offline engine.
# Usage: test/native_engine/run.sh [deep|tour [games]]
set -e
DIR="$(cd "$(dirname "$0")" && pwd)"
OUT="${TMPDIR:-/tmp}/openchess_engine_test"
c++ -std=c++17 -O2 -Wall -Wextra -o "$OUT" "$DIR/engine_test.cpp" "$DIR/../../src/local_engine.cpp"
"$OUT" "$@"
