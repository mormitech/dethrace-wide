#!/usr/bin/env bash
# Builds the engine to WebAssembly into ../build-web (needs the Emscripten SDK: set EMSDK or use ~/Code/emsdk)
set -euo pipefail
cd "$(dirname "$0")"
EMSDK_DIR="${EMSDK:-$HOME/Code/emsdk}"
# shellcheck disable=SC1091
source "$EMSDK_DIR/emsdk_env.sh" >/dev/null 2>&1
[ -f build-web/CMakeCache.txt ] || emcmake cmake -S . -B build-web -DCMAKE_BUILD_TYPE=Release -DDETHRACE_PLATFORM_SDL2=ON
cmake --build build-web -j"$(sysctl -n hw.ncpu 2>/dev/null || nproc)"
echo "built: build-web/dethrace.js + dethrace.wasm"
