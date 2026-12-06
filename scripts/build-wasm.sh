#!/usr/bin/env bash
# Builds the AlgoLang WebAssembly simulator (docs/wasm/algo_sim.js + docs/wasm/algo_sim.wasm)
# reusing the C++17 front end (Diag, AST, Lexer, Parser, Sema, Frontend) and AST interpreter.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
OUT_DIR="$ROOT/docs/wasm"
mkdir -p "$OUT_DIR"

if ! command -v em++ >/dev/null 2>&1; then
  EMSDK_DIR="${EMSDK:-$HOME/emsdk}"
  if [ -f "$EMSDK_DIR/emsdk_env.sh" ]; then
    # shellcheck disable=SC1091
    source "$EMSDK_DIR/emsdk_env.sh" >/dev/null
  else
    echo "error: em++ not found in PATH and EMSDK env script not found at $EMSDK_DIR" >&2
    exit 1
  fi
fi

em++ \
  -std=c++17 -O2 -fexceptions \
  -I "$ROOT/src" \
  "$ROOT/src/Diag.cpp" \
  "$ROOT/src/AST.cpp" \
  "$ROOT/src/Lexer.cpp" \
  "$ROOT/src/Parser.cpp" \
  "$ROOT/src/Sema.cpp" \
  "$ROOT/src/Frontend.cpp" \
  "$ROOT/src/sim/Interpreter.cpp" \
  "$ROOT/src/wasm/sim_wasm.cpp" \
  -sMODULARIZE=1 \
  -sEXPORT_NAME=createAlgoSim \
  -sENVIRONMENT=web,worker,node \
  -sALLOW_MEMORY_GROWTH=1 \
  -sDISABLE_EXCEPTION_CATCHING=0 \
  -sEXPORTED_FUNCTIONS="['_algo_web_run','_algo_web_check']" \
  -sEXPORTED_RUNTIME_METHODS="['ccall','cwrap','UTF8ToString','stringToUTF8']" \
  -o "$OUT_DIR/algo_sim.js"

echo "Built $OUT_DIR/algo_sim.js and $OUT_DIR/algo_sim.wasm"
