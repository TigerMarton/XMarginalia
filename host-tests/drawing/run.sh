#!/bin/sh
# Builds and runs the drawing core tests. DrawingCore is freestanding C++17.
#
#   host-tests/drawing/run.sh
set -e
cd "$(dirname "$0")"
BUILD_DIR="${TMPDIR:-/tmp}/$(basename "${CXX:-c++}")-drawing-tests-$(cd ../.. && pwd | cksum | cut -d" " -f1)"
mkdir -p "$BUILD_DIR"
SRC=../../src/apps_local/drawing
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -O2 $SRC/DrawingCore.cpp test_drawing.cpp \
  -o "$BUILD_DIR/test_drawing"
"$BUILD_DIR/test_drawing"
