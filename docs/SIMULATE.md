# `edgetx-lint simulate`: mixer scenarios (schema 1)

`simulate` runs **EdgeTX's own mixer** on a model and checks what a scenario
expects: channel outputs, logical switches, special functions, sounds and
timers, while sticks, switches, trainer input and telemetry change over time.
Lint proves a file loads as written and `describe` shows what it contains;
`simulate` shows what it **does**: arming, throttle cut, rates per switch
position, mode channels, flap compensation, timers, trainer hand-over and
telemetry alerts.

```sh
edgetx-lint simulate --radio tx16s --edgetx v2.12.5 [--format json] [--verbose] \
    RADIO/radio.yml MODELS/model16.yml sim/arming.json sim/rates.json
```

| Argument | Meaning |
|---|---|
| `--radio`, `--edgetx` | Pick the backend, as for `check`. Use the version the radio runs (or will run). |
| `RADIO/radio.yml` | Optional, at most one. Stick mode, switch types, trainer mapping and global functions come from it. Without it, EdgeTX's default radio settings are used. |
| `MODEL.yml` | Exactly one model. |
| `SCENARIO.json` | One or more. Each scenario starts from a fresh load of both files: nothing carries over. |
| `--format json` | Machine-readable result (below). Default: text, failures only. |
| `--verbose` | Text: print every step and check, not only failures. |

Exit status: `0` every expectation met; `1` an expectation failed, or an
input file has lint errors (the run still shows what EdgeTX loads); `2` usage
error, unreadable or malformed scenario.

## How it runs

Nothing in EdgeTX is modified; the backend links the same EdgeTX code as the
radio simulator.

- **Load:** both files go through EdgeTX's own loader (as for `check`), then
  the mixer-related part of `postModelLoad()`: `flightReset()` (timers,
  telemetry, logical switches, start-up silence), `customFunctionsReset()`,
  `logicalSwitchesInit()` (persistent sticky switches; EdgeTX ≥ 2.11),
  `restoreTimers()`, telemetry sensor timeouts, `loadCurves()`.
- **Power-on state:** switches up, sticks and pots centred, throttle at idle,
  then the scenario's `start` state. The first mixer cycle sees this state as
  the radio does at power-on (`getSwitchesPosition(startup)`).
- **Time:** 10 ms mixer cycles. Each does what the radio's mixer task does
  every 10 ms: read switches, `evalMixes(1)` (inputs, mixes, flight modes,
  logical switches, special and global functions, limits), then
  `doMixerPeriodicUpdates()` (timers, logical switch delays/durations).
- **Sticks and pots** are calibrated values, set the way EdgeTX's own gtests
  set them (`anaSetFiltered()`), through the radio's stick mode.
- **Trainer input:** `trainerInput[]`, refreshed every cycle while the student
  is connected. When the scenario disconnects the student, EdgeTX's own 1 s
  validity timeout applies.
- **Telemetry:** values set with `TelemetryItem::setValue()` by sensor label,
  in the sensor's units (e.g. volts for `EVIN`); the link counts as up while a
  scenario sends telemetry. When the scenario drops the link, EdgeTX treats
  telemetry logical switches as false, as on the radio.
- **Outputs** are `channelOutputs[]` after limits (min/max, subtrim, reverse,
  output curve), in percent: what the module sends.

**Not covered:** what the receiver does with a channel (SAFE/AS3X, servo
direction and travel on the airframe), audio output itself (a "fired" sound
is one the special function decided to play; whether the file exists on the
SD card is not checked), haptic hardware, Lua scripts, RF modules and
failsafe, the start-up throttle and switch warning screens, trims (they stay
centred), flight-mode trims and global variable edits from the UI. The bench
check stays.

## Scenario file

```json
{
  "name": "Arming",
  "note": "free text",
  "start": {"switches": {"SF": "down"}, "sticks": {"Thr": -100}},
  "steps": [
    {"note": "power on with SF down: dead", "sticks": {"Thr": 100}, "wait": 2,
     "expect": {"L1": false, "CH3": -100, "fired": []}},
    {"switches": {"SF": "up"}, "sticks": {"Thr": -100}, "wait": 1},
    {"switches": {"SF": "down"}, "wait": 1,
     "expect": {"L1": true, "fired": ["SF2"]}}
  ]
}
```

`start` (optional) is the state at power-on. Each step applies its state
changes, runs the mixer for `wait` seconds (default 0.1; at least one cycle
on the first step), then checks `expect`. Unknown keys are errors (exit 2),
so a typo can't silently skip a check.

### State keys (in `start` and in steps)

| Key | Value |
|---|---|
| `sticks` | `{"Ail": -100..100, "Ele": …, "Thr": …, "Rud": …}`; names are EdgeTX's stick names (also the radio's own labels). Right / up / forward = positive. |
| `pots` | `{"S1": -100..100, …}`; canonical names (`P1`, `SL1`, …) or the radio's labels (`S1`, `LS`, …). |
| `switches` | `{"SA": "up" \| "mid" \| "down"}`. `mid` only on 3-position switches. Momentary switches (SH): `down` = held (`pressed` and `released` also work). Unfitted switches are errors. |
| `trainer` | `{"CH1": -100..100, …}`: the student is connected and sends these channels (unset channels: 0). `false`: the student stops sending. |
| `telemetry` | `{"EVIN": 11.1, "Hold": 0}`: sensor values by label, in the sensor's units with its decimals. `null` for a sensor: it stops reporting. `false`: the whole link is lost. |
| `wait` | Seconds to run after applying the step (0..3600). |
| `note` | Free text, shown in the output. |

### Expectations (`expect`)

| Key | Value | Checks |
|---|---|---|
| `CH1`…`CH32` | number, `{"value": v, "tol": t}`, or `{"min": a, "max": b}` | Output in percent. A bare number allows ±1.0. |
| `L1`…`L64` | `true` / `false` | Logical switch state. |
| `SF1`…`SF64`, `GF1`… | `true` / `false` | The special (model) or global (radio) function's switch is active. |
| `T1`…`T3` | `{"running": bool, "value": seconds}` | `running`: the timer's value changed during this step's `wait` (use `wait` ≥ 1.5 s). `value`: the timer's current value as the radio shows it (counts down from the start value). |
| `fired`, `fired_global` | `["SF2", …]` / `["GF1", …]` | Exactly these sound/haptic functions played during this step (empty list: none). Covers the functions with a repeat setting (play track/sound/value, haptic): a function counts as fired when EdgeTX's own repeat logic (`isRepeatDelayElapsed()`) decides to play it, including `!1x` (not at start-up) and repeat intervals. |

## Output

Text (default) prints failed steps and a summary per scenario:

```
Arming (sim/arming.json)
  FAIL step 3 (t=2.00s): SF down: armed
      ✗ L1 = off (expected on)
  FAIL: 3 step(s), 1 failed
1 scenario(s) on MODELS/model16.yml (tx16s, EdgeTX v2.12.5): 1 failed
```

`--format json`:

```json
{
  "schema": 1,
  "tool": {"name": "edgetx-lint", "version": "0.3.0", "radio": "tx16s", "edgetx": "v2.12.5"},
  "model": "MODELS/model16.yml",
  "radio": "RADIO/radio.yml",
  "scenarios": [
    {"file": "sim/arming.json", "name": "Arming",
     "steps": [
       {"step": 1, "note": "…", "time_s": 2,
        "checks": [{"check": "CH3 Thr", "expected": "-100.0 ±1.0", "actual": "-100.0", "ok": true}],
        "ok": true}],
     "ok": true}],
  "lint_errors_in_inputs": false
}
```

## Pitfalls seen while writing scenarios

- **Expo applies after trainer input and after rates.** With 10 % expo, a
  70 % student input arrives as 66.3 %, half stick as 46.3 %. The
  scenario must expect what EdgeTX computes, not the nominal rate.
- **Edge-triggered logic needs the transition.** A sticky arm switch set by an
  edge on SF does not arm at power-on with SF already down; that is the point
  of the check, and a scenario has to move the switch up and down again.
- **Timers count whole seconds.** Check `running` over a `wait` of at least
  1.5 s.
