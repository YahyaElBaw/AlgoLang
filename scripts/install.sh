#!/bin/sh
# Builds and installs `algo`, `algoc`, `libalgort.a`, and (when an editor CLI is found) the IDE extension.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
PREFIX=${1:-/usr/local}

CMAKE_EXTRA=""
if [ "$(uname -s)" = "Darwin" ] && command -v brew >/dev/null 2>&1; then
    LLVM_PREFIX=$(brew --prefix llvm 2>/dev/null || true)
    if [ -n "$LLVM_PREFIX" ] && [ -d "$LLVM_PREFIX/lib/cmake/llvm" ]; then
        CMAKE_EXTRA="-DLLVM_DIR=$LLVM_PREFIX/lib/cmake/llvm"
    fi
fi

# shellcheck disable=SC2086
cmake -S "$ROOT" -B "$ROOT/build" $CMAKE_EXTRA
cmake --build "$ROOT/build" -j
cmake --install "$ROOT/build" --prefix "$PREFIX"
echo "Installed Algo to $PREFIX"

for cli in code antigravity-ide antigravity cursor codium; do
    if command -v "$cli" >/dev/null 2>&1; then
        if [ -n "${SUDO_USER:-}" ] && [ "$(id -u)" -eq 0 ]; then
            su - "$SUDO_USER" -c "\"$ROOT/scripts/install-ide.sh\"" || true
        else
            "$ROOT/scripts/install-ide.sh" || true
        fi
        break
    fi
done
