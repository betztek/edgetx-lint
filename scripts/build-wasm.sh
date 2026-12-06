#!/usr/bin/env bash
# Build one backend as WebAssembly (experimental, docs/WASM.md).
#
# usage: scripts/build-wasm.sh RADIO [EDGETX_SRC] [ENV] [DIST]
#   RADIO       tx16s | pocket
#   EDGETX_SRC  EdgeTX checkout (default: third_party/edgetx)
#   ENV         node (default: real files, for run_tests.py via a wrapper)
#               | web (in-memory files, ES module for wasm/backend.mjs)
#   DIST        output dir (default: dist-wasm/ENV)
# Needs Emscripten on PATH (source emsdk_env.sh) and scripts/setup-deps.sh.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
RADIO="${1:?usage: $0 RADIO [EDGETX_SRC] [ENV] [DIST]}"
SRC="$(cd "${2:-$ROOT/third_party/edgetx}" && pwd)"
ENV="${3:-node}"
DIST="${4:-$ROOT/dist-wasm/$ENV}"
command -v emcmake >/dev/null || { echo "emcmake not found: source emsdk_env.sh" >&2; exit 2; }

VER=$(sed -nE 's/^set\(VERSION_(MAJOR|MINOR|REVISION) "([0-9]+)"\)/\2/p' "$SRC/CMakeLists.txt" | paste -sd.)
NAME="edgetx-lint-$RADIO-v$VER"
BUILD="$ROOT/build/wasm-$ENV-$RADIO-v$VER"

emcmake cmake -S "$ROOT" -B "$BUILD" -G Ninja -Wno-dev \
  -DLINT_RADIO="$RADIO" -DEDGETX_SRC="$SRC" -DCMAKE_BUILD_TYPE=Release -DLINT_WASM_ENV="$ENV"
cmake --build "$BUILD" --target edgetx-lint-backend

mkdir -p "$DIST"
install -m 644 "$BUILD/libexec/edgetx-lint/$NAME.js" "$BUILD/libexec/edgetx-lint/$NAME.wasm" "$DIST/"
if [ "$ENV" = node ]; then
  # an executable named like a native backend, so run_tests.py --bin-dir DIST works
  printf '#!/bin/sh\nexec node "$(dirname "$0")/%s.js" "$@"\n' "$NAME" > "$DIST/$NAME"
  chmod 755 "$DIST/$NAME"
fi
echo "installed $DIST/$NAME.{js,wasm}"
