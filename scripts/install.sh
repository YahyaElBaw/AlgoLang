#!/bin/sh
# Builds and installs `algo`, `algoc`, and `libalgort.a` on Linux / macOS.
set -e
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
PREFIX=${1:-/usr/local}

cmake -S "$ROOT" -B "$ROOT/build"
cmake --build "$ROOT/build" -j
cmake --install "$ROOT/build" --prefix "$PREFIX"
echo "Installed Algo to $PREFIX"
