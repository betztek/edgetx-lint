# Maintaining edgetx-lint

Procedures: releasing, adding an EdgeTX version, and the rc-config CI that
depends on this repo. Current state and next steps: `docs/STATUS.md`.

## Releasing

Run the Release workflow on `main` with input `tag: vX.Y.Z`, matching
`VERSION`:

```sh
gh api -X POST repos/betztek/edgetx-lint/actions/workflows/release.yml/dispatches \
  -f ref=main -f 'inputs[tag]=vX.Y.Z'
```

It builds every backend, creates the tag, publishes the tarball and
smoke-tests the published Action (about 12 min). Releases are ask-first: the
owner decides when. After a release, rc-config bumps its pins (`lint.yml`) in its own PR.


## rc-config CI (`docs/rc-config/lint.yml`, live in rc-config via PRs #13, #14 and #19)

Two jobs, because GitHub bills every job as at least a full minute and
rc-config is private (rc-config PR #57: 7 billed minutes per run → 2). Each
check is a step with `if: ${{ !cancelled() }}`, so it runs and reports even
after an earlier one failed.

| Step | EdgeTX | Job | Why |
|---|---|---|---|
| lint tx16s | v2.12.6 | `ci-ok` | what the TX16S runs |
| lint pocket | v2.10.0 | `ci-ok` | what the Pocket runs |
| facts and docs | — | `ci-ok` | installs edgetx-lint (`install.sh`), `facts.py --check-ci` (its `EDGETX` = the `ci-ok` lint steps), `--check-screens`, `build_docs.py tx16s` + `pocket`, then `git diff --exit-code docs/` |
| lint pocket, upgrade preview | v2.12.6 | `preview` | shows version traps before upgrading |
| step-7 rehearsal | v2.12.6 (`EDGETX_TARGET` in the step-7 scripts) | `preview` | rc-config `scripts/step7/rehearse.sh`: stand-ins → step-7 edits → verify.sh → `sim/` scenarios (edgetx-lint `simulate`, v0.3.0) |

- **`ci-ok` is the one check that gates merges** (by convention: rulesets aren't enforced on a private free-plan repo). `preview` is `continue-on-error`.
- **Cancelling:** a new push to a PR cancels that PR's older run. Runs on `main` are never cancelled: each has its own concurrency group.
- **Files linted:** `<radio>/MODELS/*.yml <radio>/RADIO/radio.yml`.
- **`--quiet`** hides info findings.
- **Firmware upgrade:** change the `ci-ok` lint step's `edgetx` and `EDGETX` in rc-config `scripts/facts.py` in the same PR that commits the upgraded files (`ci-ok` fails if they differ). Move or drop the `preview` lint step.
- **New radio:** add a lint step to `ci-ok` (plus a backend in edgetx-lint if needed).
- Neither change touches any merge rule, because only `ci-ok` matters.
- `preview` is a separate job, not `continue-on-error` steps inside `ci-ok`, so `ci-ok` never depends on how GitHub reports tolerated failures, and a failed preview still shows red.
- **Keep in sync:** rc-config runs a copy of this file (header aside). **Any change to rc-config's `.github/workflows/lint.yml` is mirrored into `docs/rc-config/lint.yml` here in the same session** (one PR per repo). It drifted twice: to v0.2.0 until PR #15, and it missed rc-config PR #20 (v0.3.1, `--check-screens`) until PR #19. Check with `diff <(tail -n +4 docs/rc-config/lint.yml) <(tail -n +4 ../rc-config/.github/workflows/lint.yml)` (no output = in sync). A cross-repo CI check isn't worth it for two files.
- **The rehearsal is not a gate.** It goes red if a change breaks the step-7 tools or scenarios, or if today's files start passing the scenarios (then they no longer test the change). Treat red as a finding to report, not as noise.

## Adding an EdgeTX version

1. Clone it: `git clone --depth 1 --branch vX.Y.Z --recurse-submodules
   --shallow-submodules https://github.com/EdgeTX/edgetx.git /tmp/edgetx-vX.Y.Z`
2. `scripts/build.sh tx16s /tmp/edgetx-vX.Y.Z` and the same for `pocket`.
3. Run every fixture against it, compare with the nearest version, and add a
   `"vX.Y.Z"` entry to each line of `tests/fixtures/expect.json`. Don't
   assume: 2.11.8 still rejects lowercase hex escapes, which only 2.12
   accepts.
4. `python3 tests/run_tests.py --bin-dir dist/bin --update`. The goldens for
   existing tags must not change; any that does needs an explanation from
   EdgeTX's source in the PR (`CLAUDE.md` → "Goldens"). Then run the tests again without
   `--update`.
5. Add the tag to the matrices in `.github/workflows/ci.yml` (both the
   `test` and `wasm` jobs) and `release.yml`, and to the README.
