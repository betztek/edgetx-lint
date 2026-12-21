# Design notes and history

Why things are built the way they are, and what was checked along the way.
Moved here from the old `docs/HANDOFF.md` on 2026-12-20; the sections keep
their original dates. Current state and next steps: `docs/STATUS.md`.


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
