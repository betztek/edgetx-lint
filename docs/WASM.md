# WebAssembly backends (experimental)

Goal: run `check`, `describe` and `simulate` in a browser, so a static site
(no server, files never leave the user's device) can build setup sheets from
what EdgeTX actually loads. This page records the feasibility spike of
2026-12-06; nothing here is released or wired into CI yet.

## Result

The backends build with Emscripten **with zero patches to EdgeTX** and give
**byte-identical output** to the native backends.

| Backend | Builds | `run_tests.py` (Node) | Real files vs native | `.wasm` | gzip -9 |
|---|---|---|---|---|---|
| tx16s v2.12.5 | yes | 0 failures (66 runs) | identical | 4.8 MB | 2.5 MB |
| tx16s v2.10.6 | yes | 0 failures | identical | 2.6 MB | 0.97 MB |
| pocket v2.12.5 | yes | 0 failures | identical | 1.4 MB | 0.53 MB |

- **Node** (`LINT_WASM_ENV=node`): `tests/run_tests.py` runs unchanged
  through a wrapper script, including every `describe` golden and the
  `simulate` checks.
- **Browser** (`LINT_WASM_ENV=web`, headless Chromium via
  `wasm/compare-native.js`): tx16s v2.12.5 gave 81/81 identical results (exit
  code and stdout) against the native release backend: `dump-default`,
  `check --format json` and `roundtrip` on every fixture and on a real
  user's files (locally, not committed), `describe --multi` on all models,
  and `simulate` with a real scenario set. pocket v2.12.5: 60/60 on the
  fixtures.
- Speed in Chromium: compile 17–40 ms from localhost; `describe` on a radio
  plus four models about 0.3 s; one `simulate` run 75–185 ms. Native is about
  20 ms for the same `describe`; nobody will notice in a page.

### The one build change

EdgeTX's sources rely on headers that glibc/libstdc++ include transitively
(`<cstdlib>`, `<cmath>`, `<vector>`, `<algorithm>`) and Emscripten's libc++
doesn't. `CMakeLists.txt` force-includes them (`-include …`, C++ only) on
EdgeTX's `radiolib_native` and `simu_drivers` targets when `EMSCRIPTEN` is
set. That is a compiler flag in our build, not a change to EdgeTX's tree.
Native builds are unaffected.

wasm32 is ILP32 like the radio's ARM; the native x86-64 backends are LP64.
Any layout dependence would have shown up in the goldens; none did.

## Build and test

```sh
git clone --depth 1 https://github.com/emscripten-core/emsdk.git ~/emsdk
~/emsdk/emsdk install latest && ~/emsdk/emsdk activate latest   # spike used emcc 7.0.3
source ~/emsdk/emsdk_env.sh
scripts/setup-deps.sh
scripts/build-wasm.sh tx16s                       # -> dist-wasm/node/ (+ wrapper)
python3 tests/run_tests.py --bin-dir dist-wasm/node
scripts/build-wasm.sh tx16s third_party/edgetx web   # -> dist-wasm/web/
```

Browser comparison (needs a native backend, e.g. from `scripts/install.sh`):

```sh
cp wasm/index.html wasm/backend.mjs dist-wasm/web/
(cd dist-wasm/web && python3 -m http.server 8765 &)
# one JSON array of backend arguments per line; absolute file paths are
# copied into the page's in-memory file system under the same path
echo '["check","--format","json","'$PWD'/tests/fixtures/tx16s/valid/model-default.yml"]' > /tmp/cases
NODE_PATH=$(npm root -g) node wasm/compare-native.js \
  http://localhost:8765/index.html ~/.local/edgetx-lint/libexec/edgetx-lint/edgetx-lint-tx16s-v2.12.5 < /tmp/cases
```

## Browser API

`wasm/backend.mjs`: `loadBackend(url)` compiles the `.wasm` once;
`run(args, files)` writes `files` (`{path: Uint8Array}`) into a fresh
instance's in-memory file system, calls `main(args)` and returns
`{rc, stdout, stderr}`. A fresh instance per run because the C++ side keeps
global state and exits; instantiating from the compiled module is cheap.

## Open questions before building a site

- **Size.** The TX16S 2.12.5 backend is 2.5 MB gzipped because it links all
  of EdgeTX's radio library, GUI included. Not yet tried: `-Oz`,
  `wasm-opt`, LTO. A page loads only the one backend the user's
  `radio.yml` (board + semver) asks for.
- **Other versions.** v2.10.0, v2.10.7 and v2.11.8 not built yet; given that
  2.10.6 and 2.12.5 needed nothing extra, expected to work.
- **CI.** A job that builds the web backends and runs `run_tests.py` on the
  Node flavour would keep this from rotting. Not added.
- **The sheet code** (rc-config `controls_sheet.py`, `radio_art.py`) runs on
  `describe` JSON; in a page it would run under Pyodide or be ported to JS.
  Separate decision.
