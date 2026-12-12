# `edgetx-lint describe`: facts JSON (schema 1)

`describe` prints what the radio **loads** from a model, as JSON, for
documentation generators such as rc-config's `build_docs.py`. It replaces
rc-config's interim `scripts/describe.py` (see `HANDOFF.md` → "describe: why
and design" for the reasons).

```sh
edgetx-lint describe --radio tx16s --edgetx v2.10.6 [--multi Multi.txt] \
    RADIO/radio.yml MODELS/model*.yml > facts.json
```

| Option | Meaning |
|---|---|
| `--radio`, `--edgetx` | Pick the backend, as for `check`. Use the version the radio runs. |
| `RADIO/radio.yml` | Optional, at most one, any position. Loaded first: switch names and types, pot labels and stick mode come from it. Without it, EdgeTX's default radio settings are used and `"radio"` is `null`. |
| `--multi FILE` | The SD card's `Multi.txt`, to name Multi-protocol module protocols. The list lives on the SD card, not in EdgeTX. Without it `protocol.text` is empty for multi modules. |
| `--strict` | Exit 1 on lint warnings too. |
| `--compact` | One-line JSON. |

## Where the facts come from

- **State:** each file goes through `check` first (tier 1 + tier 2). The facts
  are read from what EdgeTX's own loader (`readModelYaml()` /
  `loadRadioSettingsYaml()`) left in memory. Keys the radio ignores, lines
  after a parse abort and clamped values never reach that state, so they
  can't be documented.
- **`raw`:** the token EdgeTX's own YAML writer emits for that field of the
  loaded state (the schema's writer callback, called on the field). It is
  what the radio writes back on save, not necessarily what the file says.
- **`text`:** EdgeTX's UI helpers (`getSourceString`,
  `getSwitchPositionName`, `getCurveString`, `getSwitchName`,
  `getPotLabel`), so names match the radio screen and the board's hardware
  definitions for that EdgeTX version. The radio font's icon glyphs are
  mapped: arrows become `↑ ↓ ← →`, type icons are dropped (`kind` says what a
  reference is).
- **Legacy numbers are not guessed.** A ≤2.10 file whose mix weight is
  `-1024` (GV1 in the old encoding) shows `GV1` on a 2.10 backend, and the
  stored `0` on a 2.12 backend, with the `version-trap` error in `lint`.

## Lint gate

describe never refuses to print, and never prints values the radio ignores:

- Every model carries its `check` result in `lint` (counts and findings).
- If EdgeTX's loader fails, `loaded` is `false` and only `file`, `kind`,
  `semver`, `loaded` and `lint` are present.
- Exit status: 0 clean; **1 if any input has a lint error** (or a warning
  with `--strict`); 2 usage/internal error. Callers must treat exit 1 as
  "the docs for these files describe a partly ignored file": show the
  findings, don't publish silently. rc-config's lint job is blocking, so
  this only happens there when the docs and lint jobs disagree.

## Schema 1

Additive changes (new keys) keep `schema: 1`. Renaming, removing or changing
the meaning of a key bumps it.

```text
{
  "schema": 1,
  "tool":   {"name", "version", "radio", "edgetx"},
  "radio":  RADIO | null,
  "models": [MODEL, ...]           // input order, radio.yml excluded
}
```

### Common shapes

| Shape | Keys |
|---|---|
| `SWITCH` | `raw`, `text`, `kind` (`none` `switch` `multipos` `trim` `logical` `on` `one` `flight_mode` `telemetry` `other`), `negated` (only if true). `switch`: `switch` (name), `position` (`up` `middle` `down`). `logical`/`flight_mode`: `index` (L: 1-based, FM: 0-based). `multipos`: `position` (1-based). |
| `SOURCE` | `raw`, `text`, `kind` (`none` `input` `lua` `stick` `pot` `constant` `heli` `trim` `switch` `logical` `trainer` `channel` `gvar` `timer` `radio` (TX battery, time, GPS; since v0.3.1, before `other`) `telemetry` `other`), `negated`, `index` (1-based, for `input` `channel` `gvar` `logical`). `telemetry` (since v0.3.1): `sensor` = `index` (1-based sensor slot), `label` (`""` if the slot is empty), `exists`, `field` (`value` `min` `max`). Sources point at sensors **by slot** (`tele(n)`): deleting and rediscovering sensors renumbers them, so `sensor` says which one the source hits now. |
| `VALUE` | A number that may hold a GVar or (2.11+) a source. `raw`, `text`; then either `value` (number, unit applied) or `gvar` (1-based) + `negated`, or (2.11+) `source` (`SOURCE`). |
| `FMMASK` | `mask` (bit i set = off in FM i), `active_in` (list of FM numbers), `text` (`all`, `none`, `FM0,FM2`). |
| `CURVE` | `type` (`diff` `expo` `func` `custom`), `value` (`VALUE` for diff/expo, number otherwise), `text` (`""` when diff/expo 0). |
| `LINT` | `errors`, `warnings`, `infos`, `findings`: list of `severity`, `rule`, `line`, `path`, `message`, `hint`? (same as `check --format json`). |

### RADIO

`file`, `kind: "radio"`, `semver`, `loaded`, `lint`, `board` (the backend's
board, e.g. `tx16s`), `stick_mode` (1–4), `inactivity_timer_min` (0 = off),
`switches` (all hardware switch slots: `name`, `type` = `none` `toggle`
`2pos` `3pos`, as configured in radio.yml), `pots` (`index`, `name` as
written in YAML, e.g. `P1`, `label` as shown, e.g. `S1`; since v0.3.2
`available` (EdgeTX's `IS_POT_AVAILABLE`: configured and not a flex switch)
and `type` = `none` `pot` (no detent) `pot_center` (with detent) `slider`
`multipos`).
Since v0.2.2: `global_functions[]` (same shape as a model's
`special_functions[]`) and `trainer_mix[]` (one per instructor stick in
EdgeTX's order: `stick` 0–3, `stick_text` e.g. `Rud`, `student_channel`
1-based, `mode` token `OFF` `ADD` `REPL`, `weight` %).

### MODEL

| Key | Content |
|---|---|
| `file`, `kind: "model"`, `semver`, `loaded`, `lint` | As above. `semver` is who wrote the file (write-only in EdgeTX). |
| `name`; `labels`, `bitmap` | Header. `labels`/`bitmap` only on colour radios. |
| `modules[]` | Every module slot: `index`, `slot` (`internal` `external`), `type` (writer token, e.g. `TYPE_MULTIMODULE`), `enabled`. If enabled: `protocol` (`raw` e.g. `"6,1"`, `protocol`/`subtype` numbers for multi, `text`), `channels` (`start` and `count`, 1-based start, `text` `CH1-CH8`), `failsafe` (token). |
| `trainer_mode` | Token, e.g. `OFF`, `MASTER_MULTI`. |
| `timers[]` | Only timers whose mode isn't `OFF`: `index` (1-based), `name`, `mode`, `switch` (`SWITCH`), `start_s`, `countdown_beep`, `minute_beep`, `persistent`. |
| `flight_modes[]` | FM0 and every FM with a name or switch: `index` (0-based), `name`, `switch` (empty for FM0), `fade_in_s`, `fade_out_s`; since v0.3.3 `trims[]` (`FMTRIM`, one per trim). |
| `inputs[]` | Expo lines in radio order: `line`, `input` (1-based), `input_name`, `name` (line name), `source`, `weight`, `offset` (`VALUE`, %), `curve` (`CURVE`), `switch`, `flight_modes` (`FMMASK`), `side` (`both` `positive` `negative`); since v0.3.3 `trim`: `raw` (writer token of `trimSource`), `kind` (`own`: the source stick's own trim, none for a non-stick source; `off`; `trim`: a chosen trim), `trim` (1-based trim the line really gets, `null` for none), `text`. |
| `mixes[]` | Mix lines in radio order: `line`, `channel` (1-based), `channel_name`, `name`, `source`, `weight`, `offset`, `curve`, `op` (`ADD` `MUL` `REPL`), `switch`, `flight_modes`, `include_trim`, `slow_up_s`, `slow_down_s`, `delay_up_s`, `delay_down_s`, `warning`. |
| `outputs[]` | Channels that are mixed or have non-default limits (a name alone doesn't count): `channel`, `name`, `min`, `max`, `subtrim` (`VALUE`, % of travel), `ppm_center_us`, `symmetrical`, `reversed`, `curve` (`value` index, `text`), `mixed`. |
| `curves[]` | Since v0.3.5. Every curve EdgeTX counts as used (a header or a point that isn't 0): `index` (1-based; a `CURVE` of type `custom` has the same number in `value`), `name`, `text` (how EdgeTX shows it, e.g. `CV1` without a name), `type` (`standard` `custom`), `smooth`, `points[]` (`x`, `y` in %; a standard curve's `x` are evenly spaced, a custom curve's inner `x` are stored). |
| `logical_switches[]` | Used ones: `index` (1-based), `func`, `def` (writer tokens), `v1`/`v2` decoded by family (switches for AND/OR/XOR/sticky, sources for comparisons, source + raw number for a/x tests, none for timers), `and_switch`, `delay_s`, `duration_s`. |
| `special_functions[]` | Used ones: `index` (1-based), `switch`, `func`, `def` (writer tokens), `enabled`. |
| `global_variables[]` | GVars with a name or a non-zero value: `index` (1-based), `name`, `unit` (`%` or `""`), `prec`, `values[]` (`fm` + `value`, or `fm` + `uses_fm`; FMs that just inherit FM0 are left out). |
| `switch_warnings[]` | Start-up switch warnings: `switch`, `position` (writer token, e.g. `up`, `mid`, `down`). Since v0.2.1. `switch_warning` (a string) is deprecated: v0.2.0 read a legacy key, so it is always `""`; it goes away in schema 2. |
| `screens[]` | Colour radios, since v0.3.1. Main-view screens: `screen` (1-based), `layout` (`LayoutId`, e.g. `Layout2P1`), `zones[]` (`ZONE`), `layout_options[]` (`OPTION`; unset slots left out). |
| `topbar` | Colour radios, since v0.3.1: `zones[]` (`ZONE`). Empty on 128×64 radios. |
| `telemetry_screens[]` | 128×64 radios, since v0.3.1: `screen` (1-based), `type` (`VALUES` `BARS` `SCRIPT` `NONE`), `lines[]` (`line`, `sources[]` = `column` + `source`), `bars[]` (`bar`, `source`, `min_raw`, `max_raw`), `script` (file name or null). |
| `telemetry_sensors[]` | Every used slot: `index` (1-based slot), `label`; since v0.3.2 also `type` (`custom` `calculated`), `unit` (`raw` number, `text` = EdgeTX's unit name, `-` for none), `prec`, `logs`, `persistent`, `filter`, `auto_offset`, `only_positive`, `log_column` (the CSV header EdgeTX's SD log gives it, as `logs.cpp` builds it: label plus `(unit)`; `null` with logging off). `custom`: `id`, `id_hex`, `sub_id`, `instance`, `ratio`, `offset`, `discovered_as[]`. `calculated`: `formula` (`add` `average` `min` `max` `multiply` `totalize` `cell` `consumption` `dist`), `sources[]` (`index`, `label`, `exists`, `negated` if subtracted), `cell_index` for `cell`. |
| `discovered_as[]` | Since v0.3.2. One entry per telemetry protocol the model's enabled modules speak (Multi DSM → `spektrum`, Multi FrSky D8 → `frsky_d`, Multi FrSky X/X2/R9 → `frsky_sport`, CRSF module → `crossfire`, Ghost → `ghost`): `protocol`, and, where decoded, what EdgeTX's own discovery (`<protocol>SetDefault()`) creates for this id/sub-id/instance: `label`, `known` (false = EdgeTX's table doesn't know the id, so it names the sensor after its hex id), `unit`, `prec`. Shows renamed sensors (label differs) and ids an EdgeTX version stopped decoding. Decoded for `spektrum`, `frsky_sport` and `frsky_d` only: EdgeTX's Crossfire and Ghost lookups index their tables unchecked and are only safe with ids their own decoder produced. Units follow the radio's imperial setting only when radio.yml is given. |
| `trim_settings` | Since v0.3.3. `step` (`raw` `trimInc` token, `name` = `exponential` `extra_fine` `fine` `medium` `coarse`, `units` per click = 1, 2, 4, 8, `null` for exponential), `extended` (extended trims), `range` (±128, or ±512 extended, trim units), `throttle_trim` (`trim` 1-based, `text`, `idle_only`, `throttle_reversed`). |
| `trim_test` | Since v0.3.3. How `trims[]` was measured: `move_units` (64), `variables` (switch and logical-switch names whose states were enumerated), `combinations`, `limited` (true: more than 4096 combinations, only the reference state was measured). |
| `trims[]` | Since v0.3.3. One per trim of the board (TX16S 6, Pocket 4), see "Trims" below: `index` (1-based), `source` (`SOURCE`, kind `trim`), `stick` (`Rud` `Ele` `Thr` `Ail` for trims 1–4, `null` for T5/T6), `throttle` (it is the throttle trim), `acts` (moves a channel in at least one reachable flight mode), `flight_modes[]`: FM0 and every FM with a switch: `fm`, `mode`/`from_fm`/`value` (as `FMTRIM`), `reachable` (selected in at least one measured state), `adjustable` (false: trim off or a 3-position switch in this FM, so moving it changes nothing), `channels[]`: `channel` (1-based), `name`, `up_pct` / `down_pct` (largest output change, % of travel, for a trim move up / down), `conditional` (moves only in some of the measured states that select this FM), `depends_on` (variables that decide it), `when` (`SWITCH` positions where it moves; only when exactly one variable decides it). |
| `throttle_warning_disabled`, `rssi_alarms` (`disabled`, `warning`, `critical`), `extended_limits`, `helicopter` | As loaded. |

`FMTRIM` = `trim` (1-based), `mode` (`own`; `fm`: uses FM `from_fm`'s trim; `add`: FM `from_fm`'s trim plus its own `value`; `off`: disabled in this FM; `3pos`: the trim keys act as a 3-position switch, not as a trim), `from_fm`, `value` (stored trim value in trim units, ±128 or ±512 extended; 1 unit ≈ 0.2 % of stick travel on the input). FM0 always uses its own trims (EdgeTX's `getTrimValue()`).

`ZONE` = `zone` (1-based slot of the layout or top bar), `widget` (name as stored; EdgeTX
stores at most 12 characters, e.g. `"BattCheck (A"` for the Lua widget
"BattCheck (Analog)"), `options[]` (`OPTION`). `OPTION` = `option` (1-based,
the widget's own option order), `type` (`Source` `Signed` `Unsigned` `Bool`
`String` `Color`), `raw` (writer token), and for `Source` a `source`
(`SOURCE`). Screens are read from EdgeTX's writer output of the loaded model,
because their in-memory layout changes between versions; source tokens are
decoded by EdgeTX's own reader.

## Trims (since v0.3.3)

`trims[]` says what each trim really moves, measured on EdgeTX's own mixer
instead of inferred from the settings, so every way a trim can be cut shows
up the same way: an input line with trim `off` or using another trim, a mix
line without "include trim", a curve or limit that flattens it, a flight mode
where the trim is off or a 3-position switch, a mix line gated by a switch.

- **Move:** the trim is moved by 64 trim units up and down from its loaded
  value (clamped to its range) with EdgeTX's `setTrimValue()` on the active
  flight mode, as the trim keys do (`checkTrims()`). 64 units is 12.5 % of
  stick travel on the input with normal trims; an idle-only throttle trim
  at idle moves the same. A channel "moves" if its output changes by at
  least one output unit (0.1 %).
- **Evaluate:** `evalFlightModeMixes()` then `applyLimits()`, as EdgeTX's
  own `moveTrimsToOffsets()` (trims to subtrims) compares outputs, in the
  mixer's steady-state mode (`e_perout_mode_inactive_flight_mode`, used for
  fading flight modes): no mix delays, slow-downs settle at once. Special
  functions (channel overrides, throttle cut by override, trainer) are not
  run.
- **States:** sticks centred, throttle at idle, pots centred. Every position
  of each physical switch that gates an input line, a mix line or a flight
  mode, times on/off for each logical switch used there (`trim_test`). The
  flight mode is what EdgeTX's `getFlightMode()` picks in each state, so a
  flight mode is measured only in states that select it. Logical switches
  are not evaluated: a line's `L1` is replaced by ON / !ON in a scratch copy,
  so impossible combinations (L1 on while its own condition can't be) are
  measured too. Other switches stay up; other conditions (ON, trims as
  switches, telemetry, multipos) are as at power-on. Above 4096 combinations
  only the reference state is measured (`limited`).
- The model in memory is restored afterwards; the other facts don't depend
  on the order.

Typical reading: `acts: false` for a stick trim = the trim does nothing on
this model; `conditional` with `when: [L1]` = the throttle trim reaches the
motor only while armed.

## Not (yet) covered

Crossfire/Ghost sensor decoding, Lua scripts, which option of a
Lua widget means what (option numbers only), the theme, the trainer channel map, and `postModelLoad()` fix-ups (not
simulated, same as `check`). Add keys as rc-config's docs need them.
