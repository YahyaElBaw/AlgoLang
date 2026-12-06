#!/bin/sh
# Builds and installs `algo`, `algoc`, `libalgort.a`, configures AlgoLang Studio's default projects
# directory, and installs the IDE extension (plus AlgoLang Studio if built).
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

# Configure default `.algo` projects root folder for AlgoLang Studio
TARGET_HOME=${HOME}
if [ -n "${SUDO_USER:-}" ] && [ "$(id -u)" -eq 0 ]; then
    TARGET_HOME=$(eval echo "~$SUDO_USER")
fi
PROJECTS_DIR=${ALGO_PROJECTS_DIR:-"$TARGET_HOME/Documents/AlgoLang"}
mkdir -p "$PROJECTS_DIR"

if [ "$(uname -s)" = "Darwin" ]; then
    STUDIO_CFG_DIR="$TARGET_HOME/Library/Application Support/org.algolang.studio"
else
    STUDIO_CFG_DIR="$TARGET_HOME/.config/org.algolang.studio"
fi
mkdir -p "$STUDIO_CFG_DIR"
if [ ! -f "$STUDIO_CFG_DIR/settings.json" ]; then
    cat > "$STUDIO_CFG_DIR/settings.json" <<EOF
{
  "defaultProjectsDir": "$PROJECTS_DIR",
  "theme": "dark",
  "fontSize": 14,
  "autoSave": false,
  "autoReplaceArrows": true,
  "optLevel": "O2",
  "setupCompleted": true
}
EOF
    if [ -n "${SUDO_USER:-}" ] && [ "$(id -u)" -eq 0 ]; then
        chown -R "$SUDO_USER" "$PROJECTS_DIR" "$STUDIO_CFG_DIR" || true
    fi
fi

STUDIO_BIN="$ROOT/ide/src-tauri/target/release/algolang-studio"
if [ -x "$STUDIO_BIN" ]; then
    cp "$STUDIO_BIN" "$PREFIX/bin/algolang-studio"
    chmod +x "$PREFIX/bin/algolang-studio"
    echo "Installed AlgoLang Studio to $PREFIX/bin/algolang-studio"
fi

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
