# Status

Updated: 2026-12-20

The only task list for this repo. Work in rc-config is tracked in rc-config's
own status file, not here. Design history: `docs/DESIGN.md`. Procedures
(release, new EdgeTX version, rc-config CI): `docs/MAINTAINING.md`.

## Now

- Latest release **v0.3.5** (2026-12-13): `check`, `describe` (incl. screens,
  telemetry sensors, pots, trims, `curves[]`), `simulate`. 14 backends:
  tx16s, pocket × v2.10.0, v2.10.6, v2.10.7, v2.11.8, v2.11.9, v2.12.5,
  v2.12.6. rc-config pins v0.3.5.
- WebAssembly backends: experimental, in CI (`wasm`, part of `ci-ok`), not
  released. The setup-sheet site is not started on purpose: gates and open
  decisions in `docs/WASM.md`.
- `main` has a ruleset (PR required, `ci-ok` required); GitHub enforces it
  because the repo is public.
- Dependabot watches GitHub Actions only (its submodule entry could only bump
  EdgeTX to a branch tip, never a release tag).

## Next

- [ ] With rc-config step 7: as each model's step-7 PR merges there, rc-config
  gets a blocking `simulate` step for it; drop the rehearsal once all have.
  Mirror every change to rc-config's `lint.yml` into `docs/rc-config/lint.yml`
  here (`docs/MAINTAINING.md` → rc-config CI).
- [ ] Setup-sheet web app, once `docs/WASM.md`'s gates are met (no sooner
  than about 2027-01-04), then its "Next steps" in order.

## Blocked

- Web app: waits on the owner's decisions below and on the gates.

## Owner

- [ ] Web app: where the sheet code goes public (edgetx-lint or a new repo),
  a generic fallback sheet for radios we haven't drawn, which radios next.
  `docs/WASM.md` → "Open decisions".
- [ ] Sound-file tool idea: scope sign-off before any work.
  `docs/WASM.md` → "Idea: sound-file tool".
- [ ] Optional: delete the stale `v0.1.0` tag and release (its Action never
  worked; the tarball is fine). GitHub → Releases → v0.1.0 → Delete, then
  Tags → v0.1.0 → Delete. Sessions can't delete tags.

## Later / maybe

- `postModelLoad()` fix-ups are not simulated.
- Tier 1b Companion cross-check: deferred (needs Qt6 and Rust `rs_dfu`; see
  the README).
- `simulate` limits: `docs/SIMULATE.md` → "Not covered".
- Out of scope: simulator screenshots (upstream PR #7668), macOS/Windows builds.

## Dead ends

- Dependabot `gitsubmodule` for `third_party/edgetx`: it bumps to EdgeTX's
  branch tip, never a release tag (#2, #11, both closed). New EdgeTX versions
  are added by hand.
- GitHub MCP tools: retired in cloud sessions since 2026-12-01; `gh pr` and
  other GraphQL commands are refused. Use `gh api` (REST).

## Done (recent)

- 2026-12-20 Brought in line with betztek/dev-conventions: this file
  replaces `docs/HANDOFF.md`; design history moved to `docs/DESIGN.md`,
  procedures to `docs/MAINTAINING.md`, session gotchas to `CLAUDE.md`.
- 2026-12-13 v0.3.5 released (describe `curves[]`, PR #38; one-language
  WebAssembly build, PR #37). rc-config pins it.
- 2026-12-12 Version-trap GVar count verified: `MAX_GVARS` is 9 on every
  board up to v2.10.6 (PR #36).
- 2026-12-06 v0.3.4 released: EdgeTX 2.12.6 and 2.11.9 backends,
  switch-warning and `manuallyEdited` traps. Older items: git log and
  `docs/DESIGN.md`.
