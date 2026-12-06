#!/usr/bin/env bash
# Build one backend as WebAssembly (experimental, docs/WASM.md), in both
# flavours, from one compile of EdgeTX:
#   DIST/node/<backend>{,.js,.wasm}  Node, real files; <backend> is a wrapper
#                                    script, so run_tests.py --bin-dir DIST/node works
#   DIST/web/<backend>.{js,wasm}     browser ES module for wasm/backend.mjs,
#                                    with wasm/index.html + backend.mjs copied in
#
# usage: scripts/build-wasm.sh RADIO [EDGETX_SRC] [DIST]
#   RADIO       tx16s | pocket
#   EDGETX_SRC  EdgeTX checkout (default: third_party/edgetx)
#   DIST        output dir (default: dist-wasm/)
# Needs Emscripten on PATH (source emsdk_env.sh) and scripts/setup-deps.sh.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
RADIO="${1:?usage: $0 RADIO [EDGETX_SRC] [DIST]}"
SRC="$(cd "${2:-$ROOT/third_party/edgetx}" && pwd)"
DIST="${3:-$ROOT/dist-wasm}"
command -v emcmake >/dev/null || { echo "emcmake not found: source emsdk_env.sh" >&2; exit 2; }

VER=$(sed -nE 's/^set\(VERSION_(MAJOR|MINOR|REVISION) "([0-9]+)"\)/\2/p' "$SRC/CMakeLists.txt" | paste -sd.)
NAME="edgetx-lint-$RADIO-v$VER"
BUILD="$ROOT/build/wasm-$RADIO-v$VER"

emcmake cmake -S "$ROOT" -B "$BUILD" -G Ninja -Wno-dev \
  -DLINT_RADIO="$RADIO" -DEDGETX_SRC="$SRC" -DCMAKE_BUILD_TYPE=Release
cmake --build "$BUILD" --target edgetx-lint-backend edgetx-lint-backend-web

mkdir -p "$DIST/node" "$DIST/web"
install -m 644 "$BUILD/libexec/edgetx-lint/$NAME.js" "$BUILD/libexec/edgetx-lint/$NAME.wasm" "$DIST/node/"
printf '#!/bin/sh\nexec node "$(dirname "$0")/%s.js" "$@"\n' "$NAME" > "$DIST/node/$NAME"
chmod 755 "$DIST/node/$NAME"
install -m 644 "$BUILD/web/$NAME.js" "$BUILD/web/$NAME.wasm" "$DIST/web/"
install -m 644 "$ROOT/wasm/index.html" "$ROOT/wasm/backend.mjs" "$DIST/web/"
echo "installed $DIST/{node,web}/$NAME"
