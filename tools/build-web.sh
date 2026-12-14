#!/usr/bin/env bash
# Builds the web version (Emscripten) into build-web/app: MED.html, MED.js,
# MED.wasm, favicon.ico. Serve that folder with any static web server:
#
#     tools/build-web.sh [path/to/slint-wasm-install]
#     cd build-web/app && python3 -m http.server 8000     # http://localhost:8000/MED.html
#
# Slint for wasm32-unknown-emscripten: an install of Slint's api/cpp built
# with emcmake (see docs/PLAN.md); default ~/build/deps-wasm.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
SLINT="${1:-$HOME/build/deps-wasm}"
BUILD="${MED_WEB_BUILD:-$HOME/build/medport-web}"
source "${EMSDK:-$HOME/emsdk}/emsdk_env.sh" >/dev/null 2>&1
emcmake cmake -G Ninja -S "$ROOT" -B "$BUILD" -DCMAKE_BUILD_TYPE=Release -DMED_BUILD_TESTS=OFF \
    -DSlint_DIR="$SLINT/lib/cmake/Slint" -DCMAKE_FIND_ROOT_PATH="$SLINT" >/dev/null
cmake --build "$BUILD"
mkdir -p "$ROOT/build-web/app"
cp "$BUILD"/app/MED.html "$BUILD"/app/MED.js "$BUILD"/app/MED.wasm "$BUILD"/app/favicon.ico "$ROOT/build-web/app/"
rm -rf "$ROOT/build-web/app/help" && cp -r "$BUILD/app/help" "$ROOT/build-web/app/help"
rm -rf "$ROOT/build-web/app/demos" && cp -r "$BUILD/app/demos" "$ROOT/build-web/app/demos"
echo "Built: $ROOT/build-web/app/MED.html"
