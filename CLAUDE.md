# edgetx-lint: notes for Claude

CLI + GitHub Action that validates EdgeTX model/radio YAML **with EdgeTX's own
parser, loader and writer**, and reports settings the radio would silently
ignore or misread.
Mistakes here reach real aircraft: betztek/rc-config gates its model changes
on this linter, so a false "clean" can put a broken config on a plane. When
in doubt, report a finding rather than hide one.

Conventions: betztek/dev-conventions `CONVENTIONS.md` @ `cf6ef29`. This file
wins where they differ.

## Session start

1. `git pull`. Read `docs/STATUS.md` (the only task list).
2. Run the tests against the latest release and report the result:
   `scripts/install.sh latest && python3 tests/run_tests.py --bin-dir
   ~/.local/edgetx-lint/bin`. If `main` has backend changes since that
   release, goldens can differ: build from source instead (Build & test).
3. List open PRs in both repos: `gh api
   'repos/betztek/edgetx-lint/pulls?state=open' --jq '.[]|[.number,.title]|@tsv'`
   (same for `betztek/rc-config`). Report each that isn't Dependabot's, with
   its `ci-ok` state on the current head, before other work. A PR that only
   updates STATUS can't be tracked in STATUS, so it may show up only there.
4. Repo hygiene: `gh api repos/betztek/edgetx-lint --jq
   '[.delete_branch_on_merge,.allow_squash_merge,.allow_rebase_merge]|@tsv'`
   must be `true false false`. List branches with commits not on `main` and no
   open PR. Before calling one stranded, check for a merged PR from it (`gh api
   'repos/betztek/edgetx-lint/pulls?state=closed&head=betztek:<branch>' --jq
   '.[]|select(.merged_at)|.head.sha'`): that SHA equal to the branch tip means
   clutter, not stranded work. Report either under "Needs you"; don't touch
   other sessions' branches.
5. Propose the next step from STATUS.

## Hard constraints

- **Zero patches to `third_party/edgetx`.** We only wrap the stock
  `YamlParserCalls` table (`YamlTreeWalker::get_parser_calls()`) and call
  EdgeTX's public functions. If a patch ever looks unavoidable: stop and
  report why instead.
- **Never load or dump EdgeTX YAML with a generic YAML library** (PyYAML,
  ruamel, yaml-cpp...). They misread `ON`/`OFF` etc. Compare files as bytes or
  through EdgeTX's parser. Python tests use only `json` + string ops.
  (Workflow files and `action.yml` may be parsed with PyYAML `safe_load`.)
- **Fixtures are synthetic.** They come from `dump-default` (EdgeTX's own
  writer) plus one deliberate edit each (`tests/fixtures/generate.py`).
  Never copy, quote or commit files from betztek/rc-config or any real user.
  `docs/ACCEPTANCE.md` holds counts and rule names only.
- Fixtures/goldens are byte-exact (`.gitattributes`: `-text`); the radio
  rewrites whole files on save, so round-trip diffs are structural, not
  textual.
- **Goldens are snapshots, EdgeTX is the oracle.** `--update` writes our own
  output into the expected results, so a changed golden proves nothing by
  itself. A PR that changes goldens explains each change against EdgeTX's
  source or behavior (file and function, or upstream PR). Goldens for
  existing EdgeTX tags change only with such an explanation.
- `semver` is write-only in EdgeTX: no version conversion happens on load.
- Exit codes: 0 clean, 1 findings (errors; warnings only with `--strict`),
  2 usage/internal error.

## Code gotchas

How the backend works: `.claude/rules/architecture.md` (loads when working in
`src/`, `tests/` or the build). Design history: `docs/DESIGN.md`.

- EdgeTX TRACEs go to stdout, even from static constructors: the backend
  redirects fd 1 in a `constructor(101)` and prints only to the saved fd.
  `EDGETX_LINT_TRACE=1` shows EdgeTX's traces on stderr.
- Version differences are handled in code with `ETX_VERSION_NUM` (from
  EdgeTX's `stamp.h`), `__has_include`, and SFINAE (`enumHasActive`), never by
  touching EdgeTX.

## Build & test

```sh
scripts/setup-deps.sh                      # Ubuntu 24.04: cmake, ninja, libclang, pillow, lz4...
git submodule update --init --depth 1 third_party/edgetx
scripts/checkout-edgetx.sh v2.12.6         # any tag; pulls EdgeTX's nested submodules
scripts/build.sh tx16s                     # -> dist/bin/edgetx-lint + dist/libexec/edgetx-lint/*
scripts/build.sh pocket
python3 tests/run_tests.py --bin-dir dist/bin
python3 tests/run_tests.py --bin-dir dist/bin --update   # rewrite goldens (see "Goldens" above)
```

A second EdgeTX version builds side by side from another checkout:
`scripts/build.sh tx16s /path/to/edgetx-v2.10.6` (clone with
`--recurse-submodules --shallow-submodules`). TX16S takes ~2 min on 4 cores,
Pocket ~40 s. Build one (radio, tag) at a time: two builds of the same
`build/<radio>-<tag>` at once give bogus failures.

Prefer the prebuilt release in cloud sessions: `scripts/install.sh latest`.
Build from source only when changing the backend.

WebAssembly (experimental, CI job `wasm`): build, test and the planned web
app's gates are in `docs/WASM.md`; read the gates before starting the app.

Releases, new EdgeTX versions, rc-config's CI: `docs/MAINTAINING.md`.

## Usage

```sh
edgetx-lint check --radio tx16s --edgetx v2.12.6 MODELS/*.yml RADIO/radio.yml
edgetx-lint check --radio pocket --format json model01.yml
edgetx-lint check --radio tx16s --format github --warn-unknown ...
edgetx-lint describe --radio tx16s --edgetx v2.10.6 --multi Multi.txt RADIO/radio.yml MODELS/*.yml
edgetx-lint simulate --radio tx16s --edgetx v2.12.6 RADIO/radio.yml MODELS/model16.yml sim/*.json
edgetx-lint list
<backend> dump-default model|radio     # EdgeTX's own defaults (fixture source)
<backend> roundtrip FILE               # what the radio writes back after loading
```

## Working rules

- The owner works from a phone. Claude runs every command and does all git
  work. Replies open with a numbered "Needs you" list when the owner must act.
  Ask for approvals as short yes/no lists; letter sets of proposals (A, B, C).
- Before starting a task, state its "done when" and how it will be verified
  (a command where possible). Report the command and its output as evidence.
- Also use what you changed the way a user would (run `check`/`describe`/
  `simulate` on a fixture, or the Action in CI) and put what you saw in the
  PR. Anything that turns up gets a red/green test.
- Anything only the owner can do goes in `docs/STATUS.md` → Owner, with steps.
- Use red/green TDD for linter rules and describe/simulate facts: a fixture
  that shows the problem, failing for the expected reason, before the code.
  Where it doesn't fit, say why in the commit.
- Never guess EdgeTX behavior. Cite the source file or upstream PR, or mark it
  assumed.
- Owner answers that matter later go into a file, marked `(owner, YYYY-MM-DD)`.
- Blocked network request: report the domain and reason; ask the owner to
  allowlist it. No mirrors or vendored copies.

## Git

- Default branch: `main`, the only protected branch (the ruleset requires a PR
  and `ci-ok`). Never push to it.
- One branch per session; PR into `main`.
- After the first pushed commit, open a draft PR: `gh api
  repos/betztek/edgetx-lint/pulls -f title=<intent> -f head=<branch> -f base=main
  -f body=<done when + proof command> -F draft=true`. A one-commit change gets
  a normal PR instead.
- PR body, for a phone: one or two sentences on what changes and why, then
  "Needs you" if any, then the proof. Put the rest in `<details><summary>Claude's
  notes</summary> … </details>`.
- Complex or risky PR (hard to follow from the diff): publish a private
  claude.ai HTML artifact explaining it and link it from the PR body.
- Risky diff (a new rule, a version gate, anything that could turn a finding
  into "clean"): get a review from a subagent with no conversation context,
  against the spec, style skipped, on another Claude model at least as capable
  if one is available. Fix real defects; list hypotheticals for the owner.
- Tests pass before a PR is marked ready. Done: mark it ready (`gh api -X POST
  repos/betztek/edgetx-lint/pulls/<n>/ccr/ready_for_review`) and ask the owner
  to approve. Abandoned: close it with a one-line reason as a comment.
- Claude merges after the owner approves ("merge #N"), with a merge commit,
  never squash: `gh api -X PUT repos/betztek/edgetx-lint/pulls/<n>/merge -f
  merge_method=merge -f sha=<head sha>`. Never merge locally and push.
  Afterwards confirm GitHub deleted the head branch; report it if not.
- `ci-ok` must be green on the PR's current head before a merge (the ruleset
  enforces it; pending is not green).
- Releases are ask-first: the owner decides when (`docs/MAINTAINING.md`).
- Keep the `Claude-Session:` commit trailer.

## Status

`docs/STATUS.md` is the only task list. Any commit that finishes or advances
an item updates it in the same commit. No status in this file. Keep it under
about 100 lines: results and history go in the PR body, the commit, or
`docs/DESIGN.md`.

Public repo: no "For the owner" section in the README.

## Related repos

- betztek/rc-config (private): the main user. Attach it with `add_repo`
  `access: "read"` only and never copy its files here. Its CI copies
  `docs/rc-config/lint.yml` (`docs/MAINTAINING.md`); changes there go in
  rc-config's own PR, from a session in that repo.

## Environment quirks

- The git proxy accepts pushes to the session branch only. Tag pushes and
  branch deletions return HTTP 403, so releases go through the Release
  workflow, which creates the tag.
- `gh pr …` and other GraphQL `gh` commands are refused; the GitHub MCP tools
  are retired. Use `gh api` (REST): PRs `gh api repos/O/R/pulls -f title=… -f
  head=… -f base=main -F body=@file`; CI `gh api
  repos/O/R/commits/SHA/check-runs`. Watching PRs uses `subscribe_pr_activity`.
- If `check-runs` returns 403 "Resource not accessible by personal access token"
  (seen on private rc-config, 2026-12-29), read `ci-ok` through the Actions
  API: `gh api 'repos/O/R/actions/runs?head_sha=SHA' --jq
  '.workflow_runs[].id'`, then for each id `gh api
  repos/O/R/actions/runs/ID/jobs --jq
  '.jobs[]|[.name,.status,.conclusion]|@tsv'`. No `ci-ok` job listed means
  unknown, not green.
- Build deps by hand, if `setup-deps.sh` hangs on `apt-get update` (it has):
  cmake, ninja, g++, clang are usually installed; add
  `ln -sf /usr/lib/llvm-18/lib/libclang.so.1 /usr/local/lib/libclang.so`
  (EdgeTX ≤2.10's generator only looks in `/usr/lib` and `/usr/local/lib`) and
  `pip install clang==18.1.8 pillow lz4 jinja2 asciitree pydantic`.
- Editing a source while ninja is compiling it can leave a stale object;
  `touch` it and rebuild.
- Test workflow `run:` scripts with `bash --noprofile --norc -e -o pipefail`,
  not plain `bash`: some bugs only show under `-e` (PR #4).
