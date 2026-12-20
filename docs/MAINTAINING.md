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
owner decides when. After a release, rc-config bumps its pins (`lint.yml`,
docs job) in its own PR.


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
   existing tags must not change; any that does needs an explanation from
   EdgeTX's source in the PR (`CLAUDE.md` → "Goldens"). Then run the tests again without
   `--update`.
5. Add the tag to the matrices in `.github/workflows/ci.yml` (both the
   `test` and `wasm` jobs) and `release.yml`, and to the README.
