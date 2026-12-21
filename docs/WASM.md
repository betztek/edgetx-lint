# WebAssembly backends (experimental) and the setup-sheet web app

Goal: a static website where any EdgeTX user drops in their SD card's
`RADIO/` and `MODELS/` and gets setup sheets (rc-config's controls sheets and
field cards) built from what EdgeTX actually loads. No server: the backends
run in the browser as WebAssembly, so files never leave the user's device.

Status (2026-12-06): the backends work in the browser and CI tests them. The
site itself is not started, on purpose (see "Gates").

## Decisions so far

| Decision | Who, when |
|---|---|
| The web app is for other EdgeTX users, not for the owner's own workflow (that stays: zips to a Claude session) | owner, 2026-12-05 |
| Static hosting only (e.g. GitHub Pages from a public repo); no server | owner, 2026-12-05 |
| Explore now with the cheap parts (this spike); build the site only after the gates below | owner, 2026-12-05 |
| The site takes every number from `describe` in WebAssembly, never from parsing EdgeTX YAML in JavaScript (the reason this project exists: version traps, `ON`/`OFF`, GVar encodings) | Claude, 2026-12-05; follows CLAUDE.md |

## Gates before building the site

1. ~~**The owner has checked the printed controls sheets for both radios**
   (rc-config README item 14).~~ Done 2026-12-06: both good after the Pocket
   drawing was corrected from the owner's photos (rc-config PR #31).
2. **`describe` has gone about a month without changes the sheets need.**
   Last such change v0.3.3 (2026-12-04), so about 2027-01-04 at the earliest.
   Three releases (v0.3.1–v0.3.3) landed in four days; each would have meant
   new WebAssembly files and site changes.
3. ~~**The backends work as WebAssembly.**~~ Done 2026-12-06 (this page).

## Open decisions for the owner

- **Where the sheet code lives.** `controls_sheet.py`, `radio_art.py`,
  `build_print.py` and `docs/sheets/<radio>/layout.yml` are in rc-config,
  which is private. A public site needs them in a public repo (edgetx-lint or
  a new one). The art is our own drawing (no photos, no logos), so it can be
  published; nothing from rc-config's `manuals/`, `planes/` or models goes
  along.
- **A generic fallback sheet.** Only the TX16S and Pocket are drawn. Each
  extra radio costs about 1–3 days (drawing, `layout.yml`, an edgetx-lint
  backend). A plain diagram of switches and pots by name, built from
  `describe`'s radio facts, would cover every radio we have a backend for,
  with drawings as upgrades. Without it, the site is niche.
- **Which radios next**, if any beyond the two.

## Idea: sound-file tool (todo only, not started)

Proposed by the owner, 2026-12-18; recorded as a todo, no design yet.
**Needs the owner's sign-off on scope before any work**: it widens the web
app beyond setup sheets, and it serves the owner's own radios too (see
"Decisions so far").

- **What's used:** list every sound file the models and radio play (Play
  Track special and global functions, model-name folders, the radio's own
  `SYSTEM` alerts), with the models and functions that use each, read
  through `describe`, never JavaScript YAML parsing. Flag files missing
  from the SD card.
- **Preview and mix:** play the same file side by side in each of the 8
  English voices in EdgeTX's `edgetx-sdcard-sounds` v2.12.3 (`sounds.json`:
  en-GB Libby, Ryan, GLaDOS; en-IE Emily; en-US Guy, Joshua Bardwell,
  Michelle, Sara), streamed from that repo.
- **Pick and export:** choose a voice per file, download one `SOUNDS/en`
  zip to copy onto the SD card.

## Next steps when the gates are met, in order

1. ~~**Size.**~~ Done 2026-12-12 (see "Size" below): one UI language
   took TX16S v2.12.6 from 2.52 MB to 1.06 MB gzipped. More is possible
   (`-Oz` objects, see "Size") if the site needs it.
2. **rc-config: split the sheet code from the repo (about half a day, rc-config
   PR).** The sheet code should take `describe` JSON + `layout.yml` + optional
   notes and return HTML, without repo paths or running edgetx-lint itself.
   rc-config's generated docs must come out byte-identical.
3. **Python in the page (Pyodide, includes PyYAML) or a port to
   JavaScript/TypeScript** (about 1,500 lines). Pyodide keeps one code base
   shared with rc-config but adds about 10 MB to the first load; a port means
   two copies to keep in step. Decide with step 2 in hand.
4. **Site skeleton.** Read `RADIO/radio.yml`'s `board` and `semver` (through
   the backend's own `describe`, not JavaScript YAML parsing) to pick the
   backend; load only that one; run `describe` in a Web Worker; render;
   print with the browser (the pages already set `@page` sizes). Check iOS
   Safari: it only partly honors `@page` size, so the PDF may need another
   route there.
5. **Release packaging.** `release.yml` builds the web backends and publishes
   them (release assets, and the site to GitHub Pages).
6. **Versions:** EdgeTX 3.0 once it is stable (it builds for the browser
   upstream already). A new version goes into both CI matrices (`test` and
   `wasm`; `MAINTAINING.md` "Adding an EdgeTX version").

## Spike result (2026-12-06)

The backends build with Emscripten **with zero patches to EdgeTX** and give
**byte-identical output** to the native backends.

| Backend | `run_tests.py` (Node flavour) | Browser vs reference | `.wasm` | gzip -9 |
|---|---|---|---|---|
| tx16s v2.12.5 | 0 failures | 78/78 fixtures; 81/81 against the native release on real user files (locally, not committed) | 4.8 MB | 2.5 MB |
| tx16s v2.10.6 | 0 failures | 78/78; real files identical to native | 2.6 MB | 0.97 MB |
| pocket v2.12.5 | 0 failures | 78/78 | 1.4 MB | 0.53 MB |

v2.10.0, v2.10.7, v2.11.8, v2.11.9 and v2.12.6 were first built by CI (PR #28).

Speed in Chromium: compile 17–40 ms from localhost; `describe` on a radio
plus four models about 0.3 s; one `simulate` run 75–185 ms (native: about
20 ms for the same `describe`).

### The one build change

EdgeTX's sources rely on headers that glibc/libstdc++ include transitively
(`<cstdlib>`, `<cmath>`, `<vector>`, `<algorithm>`) and Emscripten's libc++
doesn't. `CMakeLists.txt` force-includes them (`-include …`, C++ only) on
EdgeTX's `radiolib_native` and `simu_drivers` targets when `EMSCRIPTEN` is
set. That is a compiler flag in our build, not a change to EdgeTX's tree.
Native builds are unaffected. If a future EdgeTX tag fails with "no member
named X in namespace std" or "use of undeclared identifier", add the header
there.

wasm32 is ILP32 like the radio's ARM; the native x86-64 backends are LP64.
Any layout dependence would have shown up in the goldens; none did.

## Size (2026-12-12)

Most of the .wasm was fonts. EdgeTX's native builds default to
`ALL_LANGUAGES=ON`, which compiles in every translation and the Chinese,
Japanese, Korean and Taiwanese fonts. The backends print English only, so the
WebAssembly build sets EdgeTX's own option `ALL_LANGUAGES=OFF` (`CMakeLists.txt`;
`TRANSLATIONS` stays at EdgeTX's default `EN`). Native backends are unchanged.

| Backend (v2.12.6) | `.wasm` before | gzip -9 before | `.wasm` after | gzip -9 after |
|---|---|---|---|---|
| tx16s | 4.85 MB | 2.52 MB | 2.86 MB | 1.06 MB |
| pocket | 1.4 MB (v2.12.5) | 0.53 MB (v2.12.5) | 1.13 MB | 0.44 MB |

Checked locally: `run_tests.py` on the Node flavour passes (both radios).
`check --format json`, `describe` and `simulate` on rc-config's real files and
the step-7 rehearsal give the same output from the Node flavour and the
native v0.3.4 release (23/23). A radio.yml with `uiLanguage: "de"` gives the
same `describe` output on native and wasm, so the language setting doesn't
reach the output.

Tried, not kept: wasm-ld map shows the rest is mostly code. Link-time `-Oz`
saves about 0.6 %; linking EdgeTX's objects through a static archive (so only
used objects get pulled) another 1 %, because the GUI is reachable from code
the backends use. Neither is worth the change. Not tried yet: `-Oz` for the
compile (smaller code, slower `simulate`), LTO.

## How it is built

One Emscripten build per (radio, EdgeTX tag) compiles EdgeTX once and links
two targets from the same objects:

| Target | Output | Use |
|---|---|---|
| `edgetx-lint-backend` | `dist-wasm/node/<backend>.{js,wasm}` + a wrapper script `<backend>` | Node, real file system (`NODERAWFS`); `run_tests.py --bin-dir dist-wasm/node` runs it unchanged |
| `edgetx-lint-backend-web` | `dist-wasm/web/<backend>.{js,wasm}` + `index.html`, `backend.mjs` | Browser or worker ES module, in-memory files |

```sh
git clone --depth 1 https://github.com/emscripten-core/emsdk.git ~/emsdk
~/emsdk/emsdk install 7.0.3 && ~/emsdk/emsdk activate 7.0.3   # CI pins the same
source ~/emsdk/emsdk_env.sh
scripts/setup-deps.sh
scripts/build-wasm.sh tx16s                       # [EDGETX_SRC] [DIST]
python3 tests/run_tests.py --bin-dir dist-wasm/node
# browser flavour vs a reference backend (the Node flavour, or a native one)
NODE_PATH=$(npm root -g) python3 wasm/cases.py tx16s | \
  node wasm/compare.js dist-wasm/web dist-wasm/node/edgetx-lint-tx16s-v2.12.5
```

`wasm/cases.py RADIO` prints every file-only command `run_tests.py` runs on
the fixtures (dump-default, check, roundtrip, describe, simulate).
`wasm/compare.js` serves `dist-wasm/web` on a local port, runs each case in
headless Chromium and with the reference executable, and exits 1 on any
difference in exit code or stdout. To compare real files, write your own
cases (absolute paths are copied into the page's file system under the same
path); never commit real users' files.

TX16S takes about 1 min on 4 cores, Pocket about 40 s. Emscripten is not
wired to ccache.

### CI

`.github/workflows/ci.yml` job `wasm`, one leg per EdgeTX version in the
matrix, part of `ci-ok`: builds both radios, runs `run_tests.py` on the Node
flavour, runs `compare.js` (installed Google Chrome, Playwright pinned) for
the browser flavour, writes the sizes to the job summary and uploads
`dist-wasm/web` as an artifact (7 days). Emscripten (`EMSDK_VERSION`) and
Playwright are pinned in the job; bump them deliberately, in their own PR.
If the job ever blocks unrelated work, demote it with
`continue-on-error: true` rather than dropping it.

## Browser API

`wasm/backend.mjs`: `loadBackend(url)` compiles the `.wasm` once;
`run(args, files)` writes `files` (`{path: Uint8Array}`) into a fresh
instance's in-memory file system, calls `main(args)` and returns
`{rc, stdout, stderr}`. A fresh instance per run because the C++ side keeps
global state and exits; instantiating from the compiled module is cheap.
For a site, run it in a Web Worker so the page stays responsive.
