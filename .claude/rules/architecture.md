---
paths:
  - "src/**"
  - "CMakeLists.txt"
  - "tests/**"
  - "scripts/build*.sh"
---

# Architecture

- `CMakeLists.txt` adds the EdgeTX tree with `NATIVE_BUILD=ON
  DISABLE_COMPANION=ON PCB=… PCBREV=…` and links the backend against EdgeTX's
  own `radiolib_native` + `simu_drivers` object libraries (what
  `gtests-radio` links). One backend per (radio, EdgeTX tag):
  `edgetx-lint-<radio>-<tag>`. Struct layouts are compile-time per board.
- Radios: `tx16s` = `PCB=X10 PCBREV=TX16S` (`yaml_datastructs_x10.cpp`);
  `pocket` = `PCB=X7 PCBREV=POCKET` (`yaml_datastructs_128x64.cpp`).
- `src/frontend/main.cpp`: dispatcher `edgetx-lint`; finds backends in
  `$EDGETX_LINT_BACKEND_DIR`, `<bin>/../libexec/edgetx-lint`, … and execs.
- `src/backend/linter.cpp`:
  - Tier 1: instrumented parse, one line per `YamlParser::parse()` call →
    real line numbers. Unknown keys (did-you-mean from sibling tags + schema
    index for misplaced keys), wrong nesting, bad enum/number, custom-reader
    "not understood" check, bad index, duplicate key, parser abort.
  - Tier 2: `readModelYaml()` / `loadRadioSettingsYaml(false)` via simu
    FatFs on a temp copy, then `YamlTreeWalker::generate()` with a recording
    writer. Input and output values are matched by
    (schema node, bit offset, walker element-index chain) and classified:
    legacy-key (read-only `YAML_CUSTOM(..., r_*, nullptr)`), inactive
    (`*_is_active` / union member), dropped, value-lost, out-of-range,
    normalized. Values stored as zero are lossless (writer omits empty).
  - version-trap: mix/expo weight/offset/curve value numbers in the ≤2.10
    GVar encoding range, file semver vs backend version on opposite sides of
    2.11. On 2.12 these fields are 10-bit (`SourceNumVal`), so -1024 is
    stored as 0.
    Also legacy `switchWarningState` where this build's own reader (probed
    with "Bu") doesn't land in `switchWarning`'s element layout: 2.12.0–2.12.5
    pack 3 bits per switch into 2-bit elements; 2.12.6 fixed it (#7902).
  - radio.yml: checksum (radio discards the file on mismatch unless
    `manuallyEdited`), board/flavour mismatch. On ≤2.11.8 and 2.12.0–2.12.5
    (`ETX_VERSION_NUM`), `manuallyEdited: 1` with a passing checksum is an
    error: the radio's next save writes a bad checksum (EdgeTX #8093).
- `src/backend/describe.cpp`: `describe` subcommand, facts JSON (schema in
  `docs/DESCRIBE.md`) read from the loaded `g_model`/`g_eeGeneral` after
  `lintFile()`. `raw` tokens come from the schema's own writer callbacks
  (`tok()`), `text` from EdgeTX's `strhelpers` (icon glyphs mapped by
  `uiText()`). Exit 1 if any input has lint errors; facts still printed.
- `src/backend/simulate.cpp`: `simulate` subcommand, scenario JSON (schema in
  `docs/SIMULATE.md`) run on EdgeTX's own mixer after the same load as
  describe. 10 ms cycles: `getSwitchesPosition` → `evalMixes(1)` →
  `doMixerPeriodicUpdates()`. Exit 1 on a failed expectation, 2 on a bad
  scenario.
