#!/bin/sh
# Copies compiled Algo binaries and icons into ide/src-tauri/ on Linux/macOS.
set -eu

IDE_DIR=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
REPO_ROOT=$(CDPATH= cd -- "$IDE_DIR/.." && pwd)
BUILD_DIR="$REPO_ROOT/build"
BIN_DIR="$IDE_DIR/src-tauri/binaries"
ICONS_OUT="$IDE_DIR/src-tauri/icons"

TRIPLE=${1:-}
if [ -z "$TRIPLE" ] && command -v rustc >/dev/null 2>&1; then
    TRIPLE=$(rustc -vV | sed -n 's/^host: //p' | head -n 1)
fi
if [ -z "$TRIPLE" ]; then
    echo "error: unable to determine target triple (pass as first argument or install rustc)" >&2
    exit 1
fi

mkdir -p "$BIN_DIR" "$ICONS_OUT"
cp "$BUILD_DIR/algo" "$BIN_DIR/algo-$TRIPLE"
cp "$BUILD_DIR/algoc" "$BIN_DIR/algoc-$TRIPLE"
[ -f "$BUILD_DIR/libalgort.a" ] && cp "$BUILD_DIR/libalgort.a" "$BIN_DIR/libalgort.a"
chmod +x "$BIN_DIR/algo-$TRIPLE" "$BIN_DIR/algoc-$TRIPLE"

[ -f "$REPO_ROOT/icons/algo.ico" ] && cp "$REPO_ROOT/icons/algo.ico" "$ICONS_OUT/icon.ico"
[ -f "$REPO_ROOT/icons/algo.png" ] && cp "$REPO_ROOT/icons/algo.png" "$ICONS_OUT/icon.png"

echo "Prepared sidecar binaries for $TRIPLE in $BIN_DIR"
