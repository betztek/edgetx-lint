# Handoff: state and next steps

Read this and `CLAUDE.md` before starting work in a new session. Last updated
2026-12-12 (describe `curves[]`, PR #38; WebAssembly one-language build, PR #37; GVar count verified, PR #36; v0.3.5 prepared, not released). Before that
2026-12-06 (v0.3.4 released: EdgeTX 2.12.6 and 2.11.9; WebAssembly backends, PR #28; rc-config post-upgrade order).

## State

| Item | State |
|---|---|
| `main` | Since the release: WebAssembly spike (PR #28), docs, artifact actions v7/v8 (#13/#14), Dependabot config. Latest release **v0.3.4** (`b2a6aee`): check, describe (incl. screens, telemetry sensor details, fitted pots, trims), simulate; 14 backends (tx16s, pocket × v2.10.0, v2.10.6, v2.10.7, v2.11.8, v2.11.9, v2.12.5, v2.12.6). rc-config moves to v0.3.4 / 2.12.6 in rc-config PR #28. |
| v0.3.5 | **Prepared 2026-12-12, not released** (version-bump PR; the owner decides the release, it's ask-first): describe `curves[]` (PR #38: every used curve, points as EdgeTX stores them, for rc-config's helis; rc-config PR #38 renders them), WebAssembly built with one UI language (PR #37: TX16S 2.52 → 1.06 MB gzip; native unchanged). After the release: rc-config bumps its pins to v0.3.5 (`lint.yml`, docs job) and rebuilds the docs (today's models then list their `CNT` curve). |
| v0.3.4 | **Released 2026-12-06** (PR #29; release run all green, incl. Action smoke tests on v2.12.6, the first release run with `checkout@v7`): backends for EdgeTX **v2.11.9 and v2.12.6** (14 in all), `version-trap` for legacy `switchWarningState` now asks EdgeTX's own reader (no false positive on 2.12.6), new `checksum` error for `manuallyEdited: 1` with a passing checksum on ≤2.11.8 and 2.12.0–2.12.5, submodule on v2.12.6. See "EdgeTX 2.12.6 and 2.11.9". rc-config's 2.12.6 retarget: rc-config PR #28. |
| WebAssembly (experimental) | Spike 2026-12-06, PR #28: every backend builds with Emscripten, zero EdgeTX patches (force-included std headers in `CMakeLists.txt`); `run_tests.py` passes on the Node flavour; the browser flavour is byte-identical (headless Chrome, `wasm/compare.js`). CI job `wasm` (every version in the matrix, part of `ci-ok`). For a static setup-sheet site for other users (owner, 2026-12-05). **Site not started on purpose**: gates, owner decisions and next steps in `docs/WASM.md`. Not released. |
| v0.3.3 | Released 2026-12-04 (PR #24; release run all green, incl. Action smoke tests): describe `trims[]` (what each trim moves, measured on EdgeTX's mixer per flight mode), `trim_settings`, `trim_test`, `inputs[].trim`, `flight_modes[].trims`. See "describe: trims". rc-config PR #25 (merged) uses it for the controls sheets' trims line; rc-config README step 15 done. |
| v0.3.2 | Released 2026-12-01 (PR #21): `telemetry_sensors[]` details + `discovered_as[]` (EdgeTX's own id decode, Spektrum/FrSky only), radio `pots[]` `available`/`type`. See "describe: telemetry sensors and pots". |
| v0.3.1 | Released 2026-12-01 (PR #17): `describe` screen facts: `screens[]`, `topbar`, `telemetry_screens[]`, sensor info on every telemetry source, kind `radio`, top-level `builtin_widgets`; linter duplicate-key fix (2.12 top-bar zone N vs screen zone N). rc-config uses it in `facts.py --check-screens` and the docs' "Screens and widgets" tables. |
| Open PRs | None after 2026-12-06. Dependabot watches GitHub Actions only: its `gitsubmodule` entry is gone (it could only bump `third_party/edgetx` to EdgeTX's branch tip, never a release tag; it opened #2 and #11, both closed). `upload-artifact` v7 / `download-artifact` v8 merged 2026-12-06 (#13/#14; Node 24; `release.yml` first runs them at the next release). Checkout was done in PR #19. |
| Release `v0.1.0` | Published: `edgetx-lint-linux-x64.tar.gz` + `.sha256`, 8 backends (tx16s, pocket × v2.10.6, v2.10.7, v2.11.8, v2.12.5). **Its Action is broken** (see PR #4). The tarball and `scripts/install.sh v0.1.0` work. |
| PR #4 | Merged: Action fixes, CI `action` job, EdgeTX v2.10.0, this handoff. |
| Ruleset on `main` | Set by the owner: PR required + `ci-ok` check |
| Release `v0.1.1` | Published 2026-11-26: 10 backends (tx16s, pocket × v2.10.0, v2.10.6, v2.10.7, v2.11.8, v2.12.5). Release run and Action smoke tests all green. |
| CI | Matrix v2.10.0, v2.10.6, v2.10.7, v2.11.8, v2.12.5 (about 4 min before 2026-12-02; about 15 min when `apt-get` stalled on the runner's Ubuntu mirror, 3 of 5 runs on 2026-12-01). Since PR #23: `setup-deps.sh` runs apt only for what's missing (nothing, on the runners; ninja from PyPI), and the backend build uses ccache (`scripts/ci-ccache.sh`, pinned static binary + SHA-256; `actions/cache` key `ccache-<edgetx>-<sha>`, about 110 MB per version). Locally a warm cache took the TX16S 2.12.5 backend from 85 s to 13 s (508/509 hits). To bump ccache, change `VER` and `SHA256` together; `action` job; `ci-ok` aggregates both |
| rc-config CI | rc-config PR #13 enables it (see below). Merged. |
| `describe` | PR #6 merged, **released in v0.2.0** (2026-11-27): `src/backend/describe.cpp`, schema `docs/DESCRIBE.md`, fixtures `tests/fixtures/*/describe/`, parity in `docs/ACCEPTANCE.md`. |
| rc-config docs | rc-config PR #14 merged 2026-11-30: `build_docs.py`/`build_print.py` take model facts from `edgetx-lint describe` via rc-config `scripts/facts.py`; lint Action `@v0.2.0`. |
| v0.2.1 | Released 2026-12-01 (PR #7): `switch_warnings` in describe, `version-trap` for legacy `switchWarningState` on 2.12. rc-config on `@v0.2.1` since rc-config PR #15. |
| v0.2.2 | Released 2026-12-01 (PR #8): describe radio facts (`board`, `inactivity_timer_min`, `global_functions`, `trainer_mix`). rc-config PR #17 uses them and deletes describe.py. |
| rc-config step 7 | Rehearsed 2026-12-01 on 2.12.5 stand-ins (rc-config PR #16), re-run 2026-12-06 on 2.12.6 stand-ins (same result); tested text-edit tools in rc-config `scripts/step7/` (PR #17; `radio_edits.py logging` since rc-config PR #29). Waits for the 2.12.6 upgrade, then the telemetry bench; order in rc-config README "The order from here" and CHANGE-PLAN "Order of the step-7 PRs". |
| `simulate` | PR #10 merged, **released in v0.3.0** (2026-12-01); PR #15 docs. rc-config's scenarios (`sim/`, rc-config PR #18, merged) pass on the step-7 rehearsal and fail on today's files; rc-config CI runs the rehearsal as a non-blocking `rehearsal` job (rc-config PR #19, merged; first run green). rc-config's `lint`/`preview` Action stays `@v0.2.2` (check is unchanged in v0.3.0; bump whenever convenient). |

## Next steps, in order

1. ~~Merge PR #4~~ done.
2. ~~Release v0.1.1~~ done. **To release later:** run the Release workflow on
   `main` with input `tag: vX.Y.Z`, matching `VERSION`
   (`gh api -X POST repos/betztek/edgetx-lint/actions/workflows/release.yml/dispatches
   -f ref=main -f 'inputs[tag]=vX.Y.Z'`; the GitHub MCP tools were retired
   2026-12-01). It builds every backend, creates the tag, publishes the
   tarball and smoke-tests the published Action (about 12 min for v0.3.2, including an apt stall).
3. **rc-config lint:** done in rc-config PR #13 (uses `@v0.1.1`). rc-config
   is private on a free plan, so GitHub won't enforce a ruleset there.
   Instead, rc-config's `CLAUDE.md` → Git makes "`ci-ok` green on the
   current head" a hard merge rule for sessions. Follow it; never merge a
   red or pending rc-config PR.
4. **Optional:** delete the stale tag `v0.1.0` and its release, or leave them.
   Its Action never worked; the tarball is fine. Owner only: sessions can't
   push or delete tags.
5. ~~**`describe` subcommand.**~~ Done: v0.2.0, and rc-config's docs use it
   since rc-config PR #14 (acceptance 1–3). rc-config's `facts.py` keeps
   describe.py's dict shape, so its renderers didn't change; the docs diff
   was trainer mode `OFF` instead of "not set (radio default)" and the
   missing mixed outputs on the Pocket. describe.py remains only for the
   print radio-settings page (radio.yml); delete it when that moves.
6. ~~**v0.2.1**~~ released; rc-config bumped (rc-config PR #15).
7. ~~**Before the 2.12 upgrade:** re-save TX16S model16 and Pocket model00 on
   2.10.x~~ (legacy `switchWarningState`, misread by 2.12.5). **Obsolete since
   2026-12-06:** the upgrade target is 2.12.6, which reads it correctly
   (EdgeTX #7902; checked on both real files, see "EdgeTX 2.12.6 and 2.11.9").
8. ~~**v0.2.2**~~ released; rc-config PR #17 (drops describe.py) merged.
9. ~~**`simulate` subcommand (mixer tests)**~~ released in v0.3.0 (see
   "simulate: state" below). rc-config runs `scripts/step7/rehearse.sh` as a
   non-blocking `rehearsal` CI job. **When step 7 lands:** add a blocking
   `simulate` leg on the real files (`scripts/simulate.sh <radio> v2.12.5`)
   per model as its step-7 PR merges, and drop `rehearsal` once all have.
10. **Setup-sheet web app (WebAssembly):** backends done (PR #28). Don't
    start the site before the gates in `docs/WASM.md` (`describe` stable
    for about a month, so 2027-01-04 at the earliest; the owner's sheet check
    is done, 2026-12-06); then its
    "Next steps" in order. Three owner decisions are open there.

## Outstanding work (all repos, 2026-12-13)

| Who | What | Where |
|---|---|---|
| Owner | Night Vapor L4 sensor: EVIN or A2 | rc-config README item 11 |
| Owner | Upgrade day: 2.12.6, 4-in-1/ELRS firmware, DSM Tools Suite (no re-saves needed). Pocket 4-in-1 version and the controls-sheet check done 2026-12-06 | rc-config `docs/UPGRADE-TX16S.md`, `docs/UPGRADE-POCKET.md` (rc-config PR #31) |
| Owner | Feedback on the print docs | rc-config README step 10 |
| Owner | Optional: delete the stale `v0.1.0` tag/release | step 4 above |
| Owner | After upgrade day: copy Claude's radio.yml (SD Logs global function), rediscover sensors and log the telemetry bench for Cub, Timber X, Night Vapor (also answers item 11) | rc-config README "After upgrade day" step 2, `docs/TELEMETRY-BENCH.md` |
| Claude | From the upgrade-day snapshot: `radio_edits.py logging` on the radio's own 2.12.6 radio.yml, lint it, send it | rc-config `scripts/step7/radio_edits.py` |
| Claude | With the logs: `scripts/telemetry_log.py ... --write` per plane, rebuild docs + print | rc-config README item 13 |
| Claude | After the upgrade: commit the rewrite as-is, diff it against the stand-ins, then, after the telemetry bench, step 7 with `scripts/step7/` (one PR per plane/radio in CHANGE-PLAN's "Order of the step-7 PRs"; the Cub and Timber X PRs fix item 12's battery widgets; bench check each) | rc-config README step 7, `scripts/step7/README.md` |
| Claude | After step 7: helis. Prepared 2026-12-12 (`scripts/step7/heli.py`, rehearsed, rc-config PR #36); open design points for the owner in CHANGE-PLAN §6 | rc-config README step 9 |
| Owner | Web app: where the sheet code goes public (edgetx-lint or a new repo); generic fallback sheet for undrawn radios; which radios next | `docs/WASM.md` → open decisions |
| Claude | Web app, once its gates are met: WebAssembly size, rc-config sheet-code split, Pyodide vs port, site, release packaging | `docs/WASM.md` → next steps |
| Owner | Sound-file tool (list used sounds, preview the 8 English voices, export a `SOUNDS/en` zip): todo only; scope sign-off before any work | `docs/WASM.md` → "Idea: sound-file tool" |
| Claude | With step 7: blocking `simulate` leg per rebuilt model in rc-config CI; a scenario change goes in the same PR as a value change (e.g. bench-set elevator compensation) | step 9 above, rc-config `sim/README.md` |

## EdgeTX 2.12.6 and 2.11.9 (2026-12-06)

- **Released upstream 2026-11-29** (maintenance releases; 2.12.6 is the one to
  upgrade to). Diffed v2.12.5..v2.12.6 under `radio/src/storage`, the mixer,
  switches, trims and telemetry. Relevant here:
  - **#7902** `r_swtchWarn` unpacks legacy `switchWarningState` at 2 bits per
    switch (was 3 into a 2-bit field since 2.12.0) and skips unknown switches
    instead of stopping. Our old check keyed on the schema's element width, so
    it would have flagged every such file on 2.12.6. Now it calls the
    schema node's own reader on `"Bu"` and checks the result lands in element
    1: version-free, no EdgeTX patch.
  - **#8093** `writeGeneralSettings()` took the checksum before clearing
    `manuallyEdited`; `loadRadioSettingsYaml()` only cleared it on the
    stale-checksum path. So `manuallyEdited: 1` with a passing checksum
    (matching, or none/0 on a file > 25 bytes) stayed set, the first save
    wrote a file failing its own checksum, and the next boot reset the radio
    settings (upstream issue #8074). Fixed in 2.11.9 and 2.12.6; 2.10.x is
    not fixed. New `checksum` error, gated with `ETX_VERSION_NUM`
    (behaviour can't be probed without running the writer); fixture
    `broken/RADIO-manually-edited/radio.yml`. The existing hint "set
    `manuallyEdited: 1`" for a stale checksum stays safe (that path clears it).
  - Not affecting the linter or describe: extended trims stop at the normal
    limit (`checkTrims()`, key handling only; describe uses `setTrimValue()`),
    radian/degree conversion factor, Spektrum 0x18 dual battery now
    `Batt2*` for the second pack plus an RX-quality pseudo sensor (no fixture
    uses them; rc-config's docs are on 2.10.x), GX10 schema.
- **Result:** every golden on 2.11.9 equals 2.11.8 and 2.12.6 equals 2.12.5
  with version strings normalised, except the two fixes above. Existing tags'
  goldens changed only by the switch-warning hint text (now mentions 2.12.6).
- **rc-config on 2.12.6** (local run with these backends): today's files lint
  clean on v2.12.6 (2.12.5: 1 `version-trap` per radio); the step-7
  rehearsal passes with the same 94 + 7 expected failures on today's files;
  2.12.6 stand-ins differ from 2.12.5 ones only in `semver` and the corrected
  switch warnings (on 2.12.5 without the re-save, STUDENT's warning landed
  on SE mid, and SE is momentary on the Pocket). So the owner's re-saves are
  dropped and rc-config targets 2.12.6.
- **Shipped:** PR #29 → Release v0.3.4 (2026-12-06) → rc-config PR #28
  (pins v0.3.4; retargets the upgrade to 2.12.6). The CI `action` job lints
  with v2.12.6 since v0.3.4 is published (it runs the published release).

## describe: trims (v0.3.3, 2026-12-04)

- **Why:** rc-config README step 15: a line on each controls sheet saying
  how each trim acts on the model, with a warning when a trim does nothing.
  A trim can be cut in many places (input `trimSource`, a mix line without
  "include trim", a flight mode with the trim off or used as a 3-position
  switch, a curve or limit, a mix gated by a switch), so it is measured on
  EdgeTX's mixer instead of inferred from settings.
- **How (`trimFacts()` in describe.cpp):** EdgeTX's own trims-to-subtrims
  routine (`moveTrimsToOffsets()`) compares `evalFlightModeMixes()` +
  `applyLimits()` with and without trims; we do the same with a trim moved
  ±64 units via `setTrimValue()` (what `checkTrims()` calls), in the
  steady-state mixer mode `e_perout_mode_inactive_flight_mode` (no delays;
  `s_mixer_first_run_done = false` so slow-downs settle at once). Special
  functions don't run (`safetyCh[]` set to undefined, as `evalMixes()` does
  without functions: a zero-initialised `safetyCh` overrides every channel
  to 0, the first bug hit).
- **States:** a trim's effect depends on switches (rc-config's throttle trim
  reaches CH3 only while L1 = armed, because CH3 is `MAX -100` then
  `Thr REPL` while L1). So every position of each physical switch that gates
  an input line, mix line or flight mode is enumerated, and each logical
  switch used there is on/off by substituting ON / !ON in a scratch copy of
  those lines (`LogicalSwitchContext` is private to switches.cpp, and
  evaluating LS can't reach sticky/edge states statically). FM = EdgeTX's
  `getFlightMode()` in each state. Cap 4096 combinations, then reference
  state only (`trim_test.limited`). Per channel: `conditional`,
  `depends_on`, and `when` (positions) if one variable decides it.
- **rc-config results (2.10.6 and 2.12.5 alike):** all four stick trims act
  on their channel; throttle trim on CH3 only with L1 on (Cub, Timber X,
  Night Vapor; Joystick always); T5/T6 nothing. Trim down on the throttle
  shows 0 at idle (clamped at the −100 % limit), which is correct.
- **Fixture:** `describe/trims.yml` (trim off on an input, an input using
  another trim, a mix line without trim, L1-gated throttle, idle-only +
  extended + coarse, FM1 3-pos trim, FM2 `add` mode, an FM without switch);
  semantics in `run_tests.py` (also the default model: trims 1–4 move
  CH1–CH4). Every describe golden changed by the new keys only.
- **Not covered:** trims used as GVar adjust (dead code in EdgeTX:
  `trimGvar[]` is never set), multipos switches and function switches as
  gating variables (kept at power-on state), what LS conditions make
  possible (independent on/off).
- **EdgeTX quirk seen:** `applyExpos()` doesn't reset `virtualInputsTrims[]`
  for an input whose lines are all switched off, so the mix still gets the
  trim of the input's last active line. The measurement inherits that (it
  is what the radio does once the line has been active).

## describe: telemetry sensors and pots (v0.3.2, released 2026-12-01)

- **Why:** rc-config documents each plane's sensors and checks them with a
  logged bench run (rc-config `docs/TELEMETRY-BENCH.md`,
  `scripts/telemetry_log.py`). The docs showed only "28 sensors discovered".
- **What:** `telemetry_sensors[]` gains type, unit, prec, flags, ids,
  ratio/offset or formula + sources, `log_column` (the SD-log CSV header,
  built like `logs.cpp` `writeHeader()`: label + `(unit)`, cells as V) and
  `discovered_as[]`: per protocol of the model's enabled modules, what
  `<proto>SetDefault()` creates for that id. It runs on the sensor's own slot
  with save/restore (memcpy), so the loaded state is unchanged.
- **Crash found on the way:** `crossfireSetDefault` (and `ghostSetDefault`)
  index their tables by id/subId without bounds checks. A model with Multi
  and a CRSF module whose sensors came from Multi segfaulted the 2.10.6
  backend. Only Spektrum, FrSky S.Port and FrSky D (bounded table searches)
  are decoded; Crossfire/Ghost report the protocol only.
- **Result on rc-config's Carbon Cub (2.12.5):** 21 of 28 Spektrum ids known;
  `7B00`–`7B0C` unknown to EdgeTX; `Cycl` (0x4A04) has a name but 2.12.5's
  table doesn't know that id.
- **Fixture:** `describe/telemetry.yml` (Multi DSM, known / renamed / unknown
  id, calculated cell sensor), semantics in `run_tests.py`.
- **Pots (same release):** radio `pots[]` gain `available` (EdgeTX's
  `IS_POT_AVAILABLE`) and `type`, for rc-config's controls sheets
  (`scripts/controls_sheet.py`: radio photo with a line from each control to
  what it does). Every describe golden changed by these two fields only.
- **Released** 2026-12-01 (PR #21, tag on `531b44a`); rc-config bumped in rc-config PR #22. Was: release v0.3.2 (Release workflow), then in rc-config bump
  the Action and `install.sh` pins to v0.3.2 and regenerate `docs/` and
  `docs/print/` in the same PR (model pages gain the sensor table; print gains
  `controls.html`/`.pdf`). With v0.3.1, rc-config's new code falls back and
  its docs are unchanged.

## describe: screens (v0.3.1, 2026-12-01)

- **Why:** widget sources and 128×64 telemetry-screen sources point at
  sensors by slot (`tele(n)`); step 7 deletes and rediscovers sensors, which
  renumbers them, and nothing checked screens. Also: EdgeTX stores at most 12
  characters of a widget name and reloads it by exact `strcmp`, so a longer
  Lua widget name (or a renamed widget) silently leaves the zone empty.
  rc-config's TX16S Carbon Cub and Timber X have one such zone each today
  (rc-config README item 12).
- **How:** screens come from EdgeTX's writer output of the loaded model
  (`currentModelText()`), parsed as writer-format text (`parseWriterText`),
  because their in-memory form differs per version (fixed arrays ≤2.11,
  `std::string`/`std::vector` in 2.12). Source tokens go through EdgeTX's own
  `r_mixSrcRaw`, reached via the schema node `swashR.collectiveSource`
  (static function, public pointer). `builtin_widgets` comes from EdgeTX's
  widget registry (`getRegisteredWidgets()`, 2.10 free function / 2.11+
  static member).
- **Linter fix found on the way:** duplicate-key/value identity now includes
  the walker depth (`getLevel()`); on 2.12, `topbarData.zones[N]` and
  `screenData[0].layoutData.zones[N]` collided (size-0 storage, same node,
  all-zero element chain) and gave false `duplicate-key` warnings. No other
  golden changed on any version.
- **Not covered:** what a Lua widget's option N means (numbers only), themes,
  screenshots.
- **Screenshots: decided 2026-12-01 (owner).**
  - **Pocket (128×64, about 1 day): skipped.** STUDENT has one telemetry
    screen with two radio values that `describe` already states, nobody reads
    it while flying the trainer link, and the code barely carries over to the
    TX16S (direct drawing into a display buffer vs LVGL).
  - **TX16S: decide near step 7.** First a 1-day prototype with one
    question: does EdgeTX's main view (layouts, theme, Lua widgets from an SD
    tree) render headless and get captured with `lv_snapshot`, without
    patching EdgeTX? If yes, about 2–4 more days, giving images as PR
    artifacts and print-doc figures, never a pass/fail check (pixels change
    with EdgeTX versions and themes). If no, drop it or wait for upstream
    EdgeTX PR #7668 (SDL simulator automation, TX16S only, open as of
    2026-12-01).
  - Value: seeing redesigned plane screens with realistic values from a
    `simulate` scenario (armed, timer running, pack low) before the bench.
    The safety value (sensor slots, loadable widget names) is already covered
    by `describe` + rc-config `--check-screens`.

## simulate: state (2026-12-01)

- **Engine:** `src/backend/simulate.cpp`, schema and semantics in
  `docs/SIMULATE.md`. Loads like `describe`, then the mixer part of
  `postModelLoad()`; 10 ms cycles of `getSwitchesPosition` → `evalMixes(1)`
  → `doMixerPeriodicUpdates()`. Sticks via `anaSetFiltered` (calibrated),
  switches via `simuSetSwitch`, trainer via `trainerInput[]` + validity timer,
  telemetry via `TelemetryItem::setValue` + `telemetryStreaming`. "fired"
  sounds = `lastFunctionTime[i]` stamped this cycle, minus the `!1x`
  silence-period case (mirrors `isRepeatDelayElapsed()`). Zero EdgeTX patches.
- **JSON:** `J` moved from describe.cpp to `src/backend/json.h`, plus a
  parser in `json.cpp`.
- **Tests:** fixtures `tests/fixtures/<radio>/simulate/arm.yml` (generate.py;
  a 2.10.6 fixed point), scenarios `tests/fixtures/simulate/*.json`;
  `run_tests.py` section 6 (pass, wrong expectation → exit 1, malformed
  scenario → exit 2). Verified on v2.10.0, v2.11.8 and v2.12.5 builds.
- **Validated against rc-config's step-7 rehearsal:** rc-config
  `scripts/step7/rehearse.sh` (roundtrip stand-ins → step-7 edits →
  verify.sh → `scripts/simulate.sh`). 19 scenario runs pass on the rebuilt
  files; today's files fail 94 (TX16S) + 7 (Pocket) checks. A mutation run
  (inverted CH5, comp sign, timer on L1, L4 duration instead of delay, L5
  x=0, motor mix ADD, rates swapped, disarm sound at power-on, missing CH1
  reverse, trainer ADD instead of REPL) was caught 10/10.
- **Found while doing it:** rc-config `radio_edits.py` appended `customFn`
  at the end of radio.yml (not EdgeTX's writer order; fixed there); the
  Pocket's `CNT` curve is ±1 %, not ±2 % (CHANGE-PLAN corrected); expo
  applies after trainer input, so a 70 % student arrives as 66.3 % through
  10 % expo (documented in rc-config `sim/README.md`).
- **Release:** v0.3.0. The Action is unchanged (check only); rc-config runs
  simulate from the installed tarball (`install.sh v0.3.0`).

## simulate: plan (proposed 2026-12-01, kept for the reasoning)

**Why:** step 7 rebuilds every plane. Lint proves the files load as
written, and `describe` proves what they contain, but not what they *do*:
arming logic, the throttle cut, rates per switch position, CH5 per SE
position, elevator compensation and the timer. The owner's bench check finds
mistakes like these, but only after a PR is merged. The rehearsal already
caught one by hand: an inverted CH5. `simulate` runs EdgeTX's own mixer and
catches them in CI instead.

**How:** the backend already links EdgeTX's `radiolib_native` and
`simu_drivers`, which include the mixer (`evalMixes`), logical switches,
timers and special functions. EdgeTX's own gtests (`radio/src/tests/mixer.cpp`)
drive them with `simuSetSwitch()`, `anaSetFiltered()` and `evalMixes(1)`,
then read `channelOutputs[]`. No EdgeTX patch is needed.

- `edgetx-lint simulate --radio R --edgetx T RADIO/radio.yml MODEL.yml SCENARIO.json`
- A scenario is a list of steps: set sticks/switches/pots, advance N ms,
  expect channel outputs (± tolerance), logical switch states, timer running,
  special function active, trainer inputs (later).
- rc-config keeps one scenario per bench-check step per plane:
  - arming (SF↑→↓ needed; power-on with SF↓ stays dead)
  - timer (runs only above idle, stops when disarmed)
  - rates (SA ↑/–/↓ → 70/85/100 % throws, same direction)
  - SE → CH5 values
  - SB flaps + elevator compensation
  - trainer (SH with student inputs: REPL on Ail/Ele only)

  CI runs them on every model PR.
- **Not covered:** AS3X/SAFE in the receiver, real servo directions (the
  manual's Control Surface Direction page), audio, telemetry-driven alarms
  (sensor injection is possible later), binding. The bench check stays.
- **Effort:** about 1 day for the engine and tests, plus about half a day
  for rc-config scenarios for the 3 planes, SIM and STUDENT.


## describe: why and design

rc-config builds its per-aircraft docs from `scripts/describe.py`, which calls
itself interim "until `edgetx-lint describe`". This is not a language port.
The point is to move the documentation's source of truth from what the file
says to what the radio loads. A faithful port would keep the bugs below.

### Why (findings from building edgetx-lint, checked 2026-11-26 against rc-config `ea98a86`)

1. **It documents the text, not what the radio loads.** describe.py reads
   every line with `yaml.BaseLoader`. The radio drops unknown keys and stops
   at a parse abort. Docs built from the old TX16S model7 would have listed
   settings after the line where EdgeTX 2.10.6 stopped reading.
2. **Its GVar weight decoding is wrong in three places:**
   - **Expo weights:** it applies the 11-bit mix range (GV1 = −1024) to
     input/expo weights. In 2.10 these are 8-bit (`GV1_SMALL`, GV1 = −128),
     so expo GVars show as plain numbers.
   - **Mix offsets:** they use the same legacy encoding (13-bit field, large
     range) but are passed through undecoded.
   - **GV10:** it accepts −1015 / 1015 as GV10. Only GV1–GV9 exist.
3. **Its 2.12 assumption is wrong.** It assumes 2.12 reads legacy numbers as
   literal weights. Mix weight in 2.12 is a 10-bit `SourceNumVal`, so −1024 is
   stored as 0. Only EdgeTX's loader gets that right. The `semver` argument
   it takes is never used.
4. **Hand-copied hardware tables drift.** Pot labels and the Pocket's
   physical switch types are copied from EdgeTX sources per board. The
   backends have them compiled in, per board and per EdgeTX version.
5. **Its decoding rules only cover EdgeTX 2.9/2.10 on the TX16S.** After the
   2.12 upgrade rewrites the files (e.g. pots `S1` → `P1`), describe.py needs
   new rules. edgetx-lint only needs another backend.

### Design

- **Split.** `edgetx-lint describe --radio R --edgetx T FILE...` emits facts
  JSON only, with a `"schema": 1` field. rc-config's `build_docs.py` keeps the
  Markdown rendering and the `planes/*.notes.yml` prose. The radio's view and
  the documentation layer stay separate.
- **Source.** Facts come from the tier-2 state: the model after EdgeTX's
  `readModelYaml()`, i.e. exactly what the radio holds. Display names
  (sources, switch positions, curves, GVars) should come from EdgeTX's own
  helpers so they match the radio UI: `getSourceString`,
  `getSwitchPositionName`, `getCurveString` and `getGVarString` in
  `strhelpers.h` (present in 2.10.6 and 2.12.5; not yet tried from the
  backend).
- **Lint gate.** describe runs the linter first. If a file has errors, it
  either refuses (exit 1) or marks the affected values `"loaded": false`.
  Pick one when implementing and document it. Never silently document values
  the radio ignores.
- **Legacy numbers are shown as the radio stores them, not guessed.** On a 2.12
  backend a legacy −1024 shows as 0 and carries the `version-trap` finding.
- **Multi-protocol names.** describe.py resolves `subType "P,S"` through the
  SD card's `Multi.txt`. Keep that file as an optional input (`--multi FILE`),
  because the protocol list lives on the SD card, not in EdgeTX.

### Decisions taken when implementing (2026-11-27)

- **Lint gate:** describe always prints the facts of the loaded state (ignored
  values can't appear in it) with each file's findings embedded, and exits 1
  if any input has a lint error. No per-value `"loaded": false`: a value the
  radio ignored is simply absent, which is what the radio holds.
- **raw tokens** come from the schema's own writer callbacks for the field,
  so they match `roundtrip` output exactly and need no per-version decoding.
- **Display names:** `getSourceString`, `getSwitchPositionName`,
  `getCurveString`, `getSwitchName`, `getPotLabel`, `analogGetCanonicalName`
  all work from the backend on 2.10.0–2.12.5. Their font glyphs
  (`\302\2xx`) are mapped to Unicode arrows or dropped.
- **Outputs** list mixed channels and channels with non-default limits; a
  name alone doesn't count.

### Acceptance

1. **Parity:** for every model on rc-config `main` and both `baseline-*`
   branches, compare `describe.py --json` with `edgetx-lint describe` field
   by field, locally only (rc-config stays read-only, nothing copied). Every
   difference must be explained, and is expected to be one of findings 1–5
   above. Record counts and categories in `docs/ACCEPTANCE.md`; no values.
2. **Synthetic fixtures** for the decoding edge cases: expo GVar weight
   (8-bit), mix offset GVar, legacy number on 2.12, unknown key, parse abort.
3. **rc-config switch-over** (separate rc-config PR, owner approval needed):
   - `build_docs.py` calls `edgetx-lint describe` (via `scripts/install.sh`
     in CI) instead of describe.py.
   - The docs diff shows only the expected corrections.
   - rc-config `CLAUDE.md` "Numbers and switch names come only from the YAML
     (via describe.py)" becomes "only from `edgetx-lint describe` (what the
     radio loads)".
   - describe.py is deleted after one release cycle.

### Tradeoffs and effort

- **Cost:** describe.py is ~420 lines of easy-to-edit Python. The port ties
  rc-config docs to an edgetx-lint release and to the pinned EdgeTX version.
  Accepted, because a wrong number in the docs of a real aircraft costs more
  than release coupling.
- **Effort:** about 1 day.
  - JSON schema plus C++ extraction using EdgeTX helpers: half a day.
  - Parity check and fixtures: a quarter day.
  - rc-config switch-over PR: a quarter day.

## rc-config CI (`docs/rc-config/lint.yml`, live in rc-config via PRs #13, #14 and #19)

| Job | EdgeTX | In `ci-ok` | Why |
|---|---|---|---|
| `lint` tx16s | v2.10.6 | yes | what the TX16S runs |
| `lint` pocket | v2.10.0 | yes | what the Pocket runs |
| `preview` tx16s, pocket | v2.12.6 (v2.12.5 until rc-config's retarget PR) | no (`continue-on-error`) | shows version traps before upgrading |
| `docs` | — | yes | installs edgetx-lint (`install.sh`), `facts.py --check-ci` (its `EDGETX` = the `lint` matrix), `build_docs.py tx16s` + `pocket`, then `git diff --exit-code docs/` |
| `rehearsal` | v2.12.6 (`EDGETX_TARGET` in the step-7 scripts) | no (`continue-on-error`) | rc-config `scripts/step7/rehearse.sh`: stand-ins → step-7 edits → verify.sh → `sim/` scenarios (edgetx-lint `simulate`, v0.3.0) |
| `ci-ok` | — | — | `needs: [lint, docs]`, `if: always()`. **The one check that gates merges** (by convention: rulesets aren't enforced on a private free-plan repo). |

- **Files linted:** `<radio>/MODELS/*.yml <radio>/RADIO/radio.yml`.
- **`--quiet`** hides info findings.
- **Firmware upgrade:** change the `lint` leg's `edgetx` and `EDGETX` in rc-config `scripts/facts.py` in the same PR that commits the upgraded files (the docs job fails if they differ). Move or drop the `preview` leg.
- **New radio:** add one line to the `lint` matrix (plus a backend in edgetx-lint if needed).
- Neither change touches any merge rule, because only `ci-ok` matters.
- `preview` is a separate job, not `continue-on-error` legs inside `lint`, so `ci-ok` never depends on how GitHub reports tolerated failures through `needs`.
- **Keep in sync:** rc-config runs a copy of this file (header aside). **Any change to rc-config's `.github/workflows/lint.yml` is mirrored into `docs/rc-config/lint.yml` here in the same session** (one PR per repo). It drifted twice: to v0.2.0 until PR #15, and it missed rc-config PR #20 (v0.3.1, `--check-screens`) until PR #19. Check with `diff <(tail -n +4 docs/rc-config/lint.yml) <(tail -n +4 ../rc-config/.github/workflows/lint.yml)` (no output = in sync). A cross-repo CI check isn't worth it for two files.
- **`rehearsal` is not a gate.** It goes red if a change breaks the step-7 tools or scenarios, or if today's files start passing the scenarios (then they no longer test the change). Treat red as a finding to report, not as noise.

## Adding an EdgeTX version

1. Clone it: `git clone --depth 1 --branch vX.Y.Z --recurse-submodules
   --shallow-submodules https://github.com/EdgeTX/edgetx.git /tmp/edgetx-vX.Y.Z`
2. `scripts/build.sh tx16s /tmp/edgetx-vX.Y.Z` and the same for `pocket`.
3. Run every fixture against it, compare with the nearest version, and add a
   `"vX.Y.Z"` entry to each line of `tests/fixtures/expect.json`. Don't
   assume: 2.11.8 still rejects lowercase hex escapes, which only 2.12
   accepts.
4. `python3 tests/run_tests.py --bin-dir dist/bin --update`. The goldens for
   existing tags must not change. Then run the tests again without
   `--update`.
5. Add the tag to the matrices in `.github/workflows/ci.yml` (both the
   `test` and `wasm` jobs) and `release.yml`, and to the README.

## Session environment gotchas (Claude Code cloud)

- **Pushing:** the git proxy only accepts the session branch. Tag pushes and
  branch deletions return HTTP 403. That's why releases go through the Release
  workflow's `workflow_dispatch`, which creates the tag.
- **GitHub:** since 2026-12-01 the GitHub MCP tools are retired here; use
  `gh api` REST (`gh pr`/`gh issue` porcelain fails: GraphQL is refused).
  PRs: `gh api repos/O/R/pulls -f title=… -f head=… -f base=main -F body=@file`;
  CI: `gh api repos/O/R/commits/SHA/check-runs`; merge:
  `gh api -X PUT repos/O/R/pulls/N/merge -f merge_method=merge -f sha=HEAD_SHA`.
  Watching PRs still uses `subscribe_pr_activity`.
- **Merging:** only when the owner asks in chat. Use a merge commit.
- **rc-config:** attach with `add_repo` `access: "read"` only. Never copy its
  files into this repo. `docs/ACCEPTANCE.md` holds counts and rule names
  only. Branches `baseline-2.10.6` and `baseline-pocket-2.10.0` hold the
  original imports.
- **Build deps:** `scripts/setup-deps.sh`, or by hand: `libclang-18-dev`, a
  `/usr/local/lib/libclang.so` symlink (EdgeTX ≤2.10 needs it), and
  `pip install clang==18.1.8 pillow lz4 jinja2 asciitree pydantic`.
- **Faster:** `scripts/install.sh latest` (v0.3.0) gives all backends without
  building. Build from source only when changing the backend.
- **`apt-get update` can hang** in the container (2026-12-01:
  `scripts/setup-deps.sh` stuck for minutes). cmake, ninja, g++, clang and
  `libclang.so.1` were already installed; only the pip packages and the
  symlink were missing: `ln -sf /usr/lib/llvm-18/lib/libclang.so.1
  /usr/local/lib/libclang.so` plus the pip line above. Check before running
  setup-deps.
- **Several EdgeTX versions locally:** clone each tag (step 1 of "Adding an
  EdgeTX version") and run `scripts/build.sh` per (radio, tag) **one at a
  time**. Two loops building the same `build/<radio>-<tag>` dir at once
  produce bogus failures. All 6 backends (2 radios × 3 tags) take about
  10 min on 4 cores.
- **Simulating GitHub shells:** test `run:` scripts with
  `bash --noprofile --norc -e -o pipefail`, not plain `bash`. PR #4's second
  bug only shows up under `-e`.
- **Checking workflow syntax:** you may parse `action.yml` and workflow
  files with PyYAML (`yaml.safe_load`). The no-generic-YAML rule applies to
  EdgeTX files only. PR #4's first bug (an unquoted `: ` in a description)
  would have been caught this way.

## Known limitations / later

- `postModelLoad()` fix-ups are not simulated.
- Version-trap ranges use 9 GVars. Verified 2026-12-12 for every board: `MAX_GVARS`
  is an unconditional `9` in `radio/src/dataconstants.h` on v2.8.0, v2.9.0,
  v2.10.0 and v2.10.6, so the Pocket's ≤2.10 encoding is the same as the TX16S's.
- Tier 1b Companion cross-check: deferred (needs Qt6 and Rust `rs_dfu`; see the
  README).
- `simulate` limits: see `docs/SIMULATE.md` → "Not covered".
- Out of scope: simulator screenshots (PR #7668), macOS/Windows builds.
- Node 20 actions: `actions/checkout` is on v7 (PR #19; rc-config PR #21). Still on
  Node 20: `upload-artifact`/`download-artifact` v4 (Dependabot #13/#14).
