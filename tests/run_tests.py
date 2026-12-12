#!/usr/bin/env python3
"""edgetx-lint test runner.

For every installed backend (radio x EdgeTX tag) it lints every fixture under
tests/fixtures/<radio>/ and checks:
  1. valid/ fixtures: no errors, no warnings, exit 0
  2. broken/ fixtures: error+warning rule ids == tests/fixtures/expect.json,
     and every broken fixture is caught on at least one tag
  3. text output == golden file tests/expected/<tag>/<radio>/<fixture>.txt
  4. CLI contract: exit codes, --warn-unknown, --format json/github, dispatcher
  5. describe: for tests/fixtures/<radio>/describe/*.yml (+ valid/model-default.yml)
     `describe valid/RADIO/radio.yml FILE` == golden
     tests/expected/<tag>/<radio>/describe/<name>.json (tool version masked),
     exit 1 iff the embedded lint has errors, plus semantic checks per fixture.
     describe/ fixtures are inputs for these tests only; the check loop skips them.
  6. simulate: simulate/ fixtures lint clean; every scenario in SIM_RUNS (tests/fixtures/simulate/*.json on
     tests/fixtures/<radio>/simulate/*.yml and valid/ models) passes, a
     scenario with a wrong expectation fails with exit 1 and the right check,
     and scenario format errors exit 2. Same scenarios on every radio and tag.

usage: run_tests.py --bin-dir DIR [--update]
  DIR holds the `edgetx-lint` dispatcher and/or edgetx-lint-<radio>-<tag>
  backends (a dist/ tree or a flat dir of symlinks both work).

No YAML library is used anywhere: outputs are compared as text, and the JSON
format is parsed with the stdlib json module.
"""

import argparse
import glob
import json
import os
import re
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FIX = os.path.join(ROOT, "tests", "fixtures")
EXP = os.path.join(ROOT, "tests", "expected")

failures = []


def fail(msg):
    failures.append(msg)
    print("FAIL:", msg)


def find_backends(bin_dir):
    found = {}
    for d in (bin_dir, os.path.join(bin_dir, "..", "libexec", "edgetx-lint"),
              os.path.join(bin_dir, "libexec", "edgetx-lint")):
        for p in glob.glob(os.path.join(d, "edgetx-lint-*-v*")):
            m = re.match(r"edgetx-lint-([a-z0-9]+)-(v[0-9.]+)$", os.path.basename(p))
            if m and os.access(p, os.X_OK):
                found.setdefault((m.group(1), m.group(2)), os.path.abspath(p))
    return found


def run(cmd):
    p = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True)
    return p.returncode, p.stdout, p.stderr


def fixtures(radio):
    files = glob.glob(os.path.join(FIX, radio, "**", "*.yml"), recursive=True)
    return sorted(os.path.relpath(f, ROOT) for f in files)


def rules_of(json_out):
    doc = json.loads(json_out)
    rules = set()
    for f in doc["files"]:
        for x in f["findings"]:
            if x["severity"] in ("error", "warning"):
                rules.add(x["rule"])
    return rules, doc["summary"]


def check_fixtures(radio, tag, exe, expect, update, caught):
    for rel in fixtures(radio):
        sub = os.path.relpath(rel, os.path.join("tests", "fixtures", radio))
        kind = sub.split(os.sep)[0]
        if kind == "describe":
            continue  # describe inputs: see check_describe()
        if kind == "simulate":
            # simulate inputs: must lint clean on every tag; see check_simulate()
            rc, out, err = run([exe, "check", rel])
            if rc != 0:
                fail(f"{radio} {tag} {sub}: simulate fixture does not lint clean (rc={rc})\n{out}{err}")
            continue

        rc, out, err = run([exe, "check", "--format", "json", rel])
        if rc == 2:
            fail(f"{radio} {tag} {sub}: internal/usage error: {err.strip()}")
            continue
        rules, summary = rules_of(out)

        if kind == "valid":
            if rules or rc != 0:
                fail(f"{radio} {tag} {sub}: valid fixture not clean: {sorted(rules)} rc={rc}")
        else:
            want = expect.get(sub, {}).get(tag)
            if want is None:
                fail(f"{radio} {tag} {sub}: no entry in expect.json")
            elif set(want) != rules:
                fail(f"{radio} {tag} {sub}: rules {sorted(rules)} != expected {sorted(want)}")
            if rules:
                caught.add((radio, sub))
            want_rc = 1 if summary["errors"] else 0
            if rc != want_rc:
                fail(f"{radio} {tag} {sub}: exit {rc}, expected {want_rc}")

        # golden text output
        rc, out, _ = run([exe, "check", rel])
        golden = os.path.join(EXP, tag, radio, sub + ".txt")
        if update:
            os.makedirs(os.path.dirname(golden), exist_ok=True)
            with open(golden, "w", newline="") as f:
                f.write(out)
        elif not os.path.exists(golden):
            fail(f"{radio} {tag} {sub}: missing golden {os.path.relpath(golden, ROOT)}")
        else:
            with open(golden, newline="") as f:
                if f.read() != out:
                    fail(f"{radio} {tag} {sub}: output differs from golden "
                         f"{os.path.relpath(golden, ROOT)} (run with --update to see)")


def check_cli(radio, tag, exe):
    typo = f"tests/fixtures/{radio}/broken/typo-key.yml"
    valid = f"tests/fixtures/{radio}/valid/model-default.yml"

    rc, out, _ = run([exe, "check", "--warn-unknown", typo])
    if rc != 0 or "warning [unknown-key]" not in out:
        fail(f"{radio} {tag}: --warn-unknown should downgrade to warning and exit 0 (rc={rc})")

    rc, _, _ = run([exe, "check", "--warn-unknown", "--strict", typo])
    if rc != 1:
        fail(f"{radio} {tag}: --strict should fail on warnings (rc={rc})")

    rc, out, _ = run([exe, "check", "--format", "github", typo])
    if rc != 1 or not out.startswith("::error file="):
        fail(f"{radio} {tag}: --format github output/exit wrong (rc={rc})")

    rc, out, _ = run([exe, "check", valid])
    if rc != 0:
        fail(f"{radio} {tag}: valid file exit {rc}")

    rc, _, _ = run([exe, "check", "--bogus", valid])
    if rc != 2:
        fail(f"{radio} {tag}: unknown option should exit 2 (rc={rc})")

    rc, _, _ = run([exe, "check", "--radio", "nope", valid])
    if rc != 2:
        fail(f"{radio} {tag}: wrong --radio should exit 2 (rc={rc})")

    rc, out, _ = run([exe, "check", "--format", "json", "tests/does-not-exist.yml"])
    if rc != 1 or json.loads(out)["files"][0]["findings"][0]["rule"] != "io-error":
        fail(f"{radio} {tag}: missing file should be an io-error finding (rc={rc})")


def tag_tuple(tag):
    return tuple(int(x) for x in tag.lstrip("v").split("."))


TOOL_VERSION = re.compile(r'("tool": \{\n    "name": "edgetx-lint",\n    "version": )"[^"]*"')


def describe_fixtures(radio):
    files = sorted(glob.glob(os.path.join(FIX, radio, "describe", "*.yml")))
    files.append(os.path.join(FIX, radio, "valid", "model-default.yml"))
    return [os.path.relpath(f, ROOT) for f in files]


def lint_rules(model, severity=None):
    return {f["rule"] for f in model["lint"]["findings"]
            if severity is None or f["severity"] == severity}


def describe_semantics(radio, tag, name, doc):
    """Key edge cases, read from the JSON (not just golden diffs)."""
    where = f"{radio} {tag} describe/{name}"
    model = doc["models"][0]
    old = tag_tuple(tag) < (2, 11)

    def check(cond, msg):
        if not cond:
            fail(f"{where}: {msg}")

    if name == "radio-describe":
        r = doc["radio"]
        check(r["lint"]["errors"] == 0 and r["lint"]["warnings"] == 0, "radio-describe radio.yml not clean")
        check(r["board"] == radio, f"board {r['board']!r} != {radio}")
        check(r["inactivity_timer_min"] == 15, f"inactivity {r['inactivity_timer_min']}")
        gf = r["global_functions"]
        check(len(gf) == 1 and gf[0]["func"] == "VOLUME" and gf[0]["switch"]["kind"] == "on",
              f"global functions wrong: {gf}")
        tm = [(t["stick_text"], t["student_channel"], t["mode"], t["weight"]) for t in r["trainer_mix"]]
        check(tm == [("Rud", 1, "OFF", 100), ("Ele", 2, "ADD", 70), ("Thr", 3, "OFF", 100),
                     ("Ail", 4, "ADD", 70)], f"trainer mix wrong: {tm}")
    if name in ("rich", "model-default"):
        check(model["lint"]["errors"] == 0 and model["lint"]["warnings"] == 0,
              f"expected clean lint, got {sorted(lint_rules(model))}")
        check(doc["radio"] and doc["radio"]["lint"]["errors"] == 0, "radio.yml not clean")
    if name in ("model-default", "radio-describe"):
        # default model: CH1..CH4 = I0..I3 = Rud, Ele, Thr, Ail, each with its own
        # trim. The throttle is at idle: trim down can't go below the -100 % limit.
        got = {t["index"]: [(c["channel"], c["up_pct"] > 0, c["down_pct"] < 0, c["conditional"])
                            for f in t["flight_modes"] for c in f["channels"]]
               for t in model["trims"]}
        want = {i: [(i, True, i != 3, False)] for i in range(1, 5)}
        want.update({i: [] for i in got if i > 4})
        check(got == want, f"default trims {got}")
        check(model["trim_test"]["variables"] == [] and model["trim_test"]["combinations"] == 1,
              f"trim_test {model['trim_test']}")
    if name == "expo-gvar-weight":
        w = model["inputs"][0]["weight"]
        check(w.get("gvar") == 3 and not w.get("negated"), f"input weight not GV3: {w}")
    elif name == "mix-gvar-offset":
        o = model["mixes"][0]["offset"]
        check(o.get("gvar") == 2 and o.get("negated") is True, f"mix offset not -GV2: {o}")
    elif name == "legacy-number-2.12":
        w = model["mixes"][0]["weight"]
        if old:
            check(w.get("text") == "GV1" and w.get("gvar") == 1, f"weight not GV1: {w}")
            check("version-trap" not in lint_rules(model), "unexpected version-trap")
        else:
            check(w.get("value") == 0 and "gvar" not in w, f"weight not stored as 0: {w}")
            check("version-trap" in lint_rules(model), "missing version-trap finding")
    elif name == "switch-warning":
        sw = model["switch_warnings"]
        check(sw == [{"switch": "SB", "position": "up"}], f"switch warnings not SB up: {sw}")
    elif name == "legacy-switch-warning":
        # EdgeTX 2.12.0-2.12.5's legacy switchWarningState reader packs 3 bits
        # per switch into a 2-bit-per-switch field: SB up loads as SB mid.
        # 2.12.6 (EdgeTX #7902) unpacks it at 2 bits.
        sw = model["switch_warnings"]
        want = "mid" if (2, 12) <= tag_tuple(tag) < (2, 12, 6) else "up"
        check(sw == [{"switch": "SB", "position": want}], f"switch warnings not SB {want}: {sw}")
        check(("version-trap" in lint_rules(model)) == (want == "mid"),
              "version-trap finding wrong for legacy switchWarningState")
    elif name == "unknown-key":
        facts = json.dumps({k: v for k, v in model.items() if k != "lint"})
        check("expoWeight" not in facts and "37" not in facts,
              "ignored key/value leaked into describe output")
        check("unknown-key" in lint_rules(model, "error"), "missing unknown-key finding")
        check(len(model["mixes"]) == 4, "mixes lost")
    elif name == "parse-abort":
        aborts = tag_tuple(tag) < (2, 12)
        check(("parse-aborted" in lint_rules(model)) == aborts,
              f"parse-aborted finding {'missing' if aborts else 'unexpected'}")
        lines = [x["line"] for x in model.get("mixes", [])]
        if aborts:
            check(not [ln for ln in lines if ln >= 3],
                  f"mixes after the abort line still described: {lines}")
        else:
            check(lines == [1, 2, 3, 4], f"mixes {lines}")
    elif name == "curves":
        cv = model["curves"]
        got = [(c["index"], c["text"], c["type"], c["smooth"], [(p["x"], p["y"]) for p in c["points"]])
               for c in cv]
        want = [(1, "ThN", "standard", False, [(-100, -100), (-50, 30), (0, 30), (50, 30), (100, 30)]),
                (2, "C2", "custom", True, [(-100, -100), (-50, -20), (20, 40), (100, 100)]),
                (3, "CV3", "standard", False, [(-100, 50), (0, -50), (100, 75)])]
        check(got == want, f"curves {got}")
        c = model["mixes"][0]["curve"]
        check(c["type"] == "custom" and c["value"] == 1 and c["text"] == "ThN", f"mix curve {c}")
    elif name == "screens":
        check(model["lint"]["errors"] == 0 and model["lint"]["warnings"] == 0,
              f"expected clean lint, got {sorted(lint_rules(model))}")
        vfas = {"index": 1, "label": "VFAS", "exists": True, "field": "value"}
        empty = {"index": 6, "label": "", "exists": False, "field": "value"}
        if model["screens"]:  # color radio: main view + top bar
            check(not model["telemetry_screens"], "telemetry screens on a color radio")
            bw = doc["builtin_widgets"]
            check({"Value", "Timer", "Outputs"} <= set(bw), f"builtin widgets {bw}")
            z = model["screens"][0]["zones"]
            got = [(x["zone"], x["widget"], x["options"][0]["source"].get("sensor")) for x in z]
            check(got == [(1, "Value", vfas), (2, "Value", empty)], f"zones {got}")
            check(z[0]["options"][0]["raw"] == "tele(0)", "raw token")
            tb = model["topbar"]["zones"]
            check(len(tb) == 1 and tb[0]["options"][0]["source"]["kind"] == "radio"
                  and tb[0]["options"][0]["raw"] == "TX_VOLTAGE", f"topbar {tb}")
        else:  # 128x64: telemetry screens
            ts = model["telemetry_screens"]
            check([t["type"] for t in ts] == ["VALUES", "BARS"], f"types {ts}")
            src = [c["source"] for c in ts[0]["lines"][0]["sources"]]
            check(src[0].get("sensor") == vfas and src[1]["kind"] == "radio", f"line 1 {src}")
            b = ts[1]["bars"][0]
            check(b["source"].get("sensor") == vfas and b["max_raw"] == "100", f"bar {b}")
            check(not model["topbar"]["zones"], "topbar on a 128x64 radio")
            check(doc["builtin_widgets"] == [], "builtin widgets on a 128x64 radio")
    elif name == "telemetry":
        check(model["lint"]["errors"] == 0 and model["lint"]["warnings"] == 0,
              f"expected clean lint, got {sorted(lint_rules(model))}")
        ts = {t["label"]: t for t in model["telemetry_sensors"]}
        check(list(ts) == ["Erpm", "Pack", "7B00", "Cell"], f"sensors {list(ts)}")
        e, p, u, c = ts["Erpm"], ts["Pack"], ts["7B00"], ts["Cell"]
        check(e["type"] == "custom" and e["id"] == 0x2000 and e["id_hex"] == "0x2000"
              and e["unit"] == {"raw": 18, "text": "rpm"} and e["ratio"] == 1 and e["offset"] == 1,
              f"Erpm {e}")
        check(e["discovered_as"] == [{"protocol": "spektrum", "label": "Erpm", "known": True,
                                      "unit": {"raw": 18, "text": "rpm"}, "prec": 0}],
              f"Erpm discovered_as {e['discovered_as']}")
        check(p["discovered_as"][0]["label"] == "EVIN" and p["discovered_as"][0]["known"],
              f"renamed sensor's EdgeTX name {p['discovered_as']}")
        check(u["discovered_as"][0]["known"] is False and u["log_column"] is None and not u["logs"],
              f"unknown id {u}")
        check([e["log_column"], p["log_column"], c["log_column"]] == ["Erpm(rpm)", "Pack(V)", "Cell(V)"],
              "log columns")
        check(c["type"] == "calculated" and c["formula"] == "cell" and "discovered_as" not in c
              and c["sources"] == [{"index": 2, "label": "Pack", "exists": True}], f"calculated {c}")
    elif name == "trims":
        check(model["lint"]["errors"] == 0 and model["lint"]["warnings"] == 0,
              f"expected clean lint, got {sorted(lint_rules(model))}")
        ts = model["trim_settings"]
        check(ts["step"]["name"] == "coarse" and ts["step"]["units"] == 8 and ts["extended"]
              and ts["range"] == 512 and ts["throttle_trim"]["trim"] == 3
              and ts["throttle_trim"]["idle_only"], f"trim settings {ts}")
        tt = model["trim_test"]
        check(tt["variables"] == ["SB", "SC", "L1"] and tt["combinations"] == 18
              and not tt["limited"], f"trim_test {tt}")
        check([i["trim"]["kind"] for i in model["inputs"]] == ["off", "own", "own", "trim"]
              and model["inputs"][3]["trim"]["trim"] == 1, "input trim sources")
        tr = {t["index"]: t for t in model["trims"]}
        check(len(tr) >= 4 and all(not t["acts"] for i, t in tr.items() if i not in (1, 3)),
              "only the Rud and Thr trims should act")
        fms = {f["fm"]: f for f in tr[1]["flight_modes"]}
        check(sorted(fms) == [0, 1, 2] and all(f["reachable"] for f in fms.values()),
              f"flight modes measured {sorted(fms)}")
        # Rud trim: cut on input 1, moves CH4 through input 4; a 3-pos switch in FM1
        check([c["channel"] for c in fms[0]["channels"]] == [4]
              and [c["channel"] for c in fms[2]["channels"]] == [4], "Rud trim channels")
        check(fms[1]["mode"] == "3pos" and not fms[1]["adjustable"] and not fms[1]["channels"],
              f"Rud trim FM1 {fms[1]}")
        # Ele trim: FM2 adds its own value to FM0's
        e2 = [f for f in tr[2]["flight_modes"] if f["fm"] == 2][0]
        check(e2["mode"] == "add" and e2["from_fm"] == 0 and e2["value"] == 5, f"Ele FM2 {e2}")
        # Thr trim: CH3 only while L1 is on, in every flight mode
        for f in tr[3]["flight_modes"]:
            c = f["channels"]
            check(len(c) == 1 and c[0]["channel"] == 3 and c[0]["conditional"]
                  and c[0]["depends_on"] == ["L1"]
                  and [w["raw"] for w in c[0]["when"]] == ["L1"]
                  and c[0]["up_pct"] == 12.5 and c[0]["down_pct"] == -12.5,
                  f"Thr trim FM{f['fm']} {c}")
        check(tr[3]["throttle"] and not tr[1]["throttle"], "throttle flag")
        f1 = [f for f in model["flight_modes"] if f["index"] == 1][0]
        check([(x["mode"], x["value"]) for x in f1["trims"][:3]] == [("3pos", 0), ("fm", 0), ("own", 10)],
              f"FM1 trims {f1['trims']}")
    elif name == "rich":
        check(model["name"] == "Rich", f"name {model['name']!r}")
        t = model["timers"]
        check(len(t) == 1 and t[0]["name"] == "Flt" and t[0]["switch"]["raw"] == "SA2"
              and t[0]["start_s"] == 300, f"timers {t}")
        fm = [f for f in model["flight_modes"] if f["index"] == 1]
        check(fm and fm[0]["name"] == "Launch" and fm[0]["switch"]["raw"] == "SB0",
              f"flight modes {model['flight_modes']}")
        mx = model["mixes"][0]
        check(mx["name"] == "Ail" and mx["switch"]["raw"] == "SC2"
              and 1 not in mx["flight_modes"]["active_in"]
              and 0 in mx["flight_modes"]["active_in"], f"mix 1 {mx}")
        check(model["inputs"][0]["name"] == "Low", "input name")
        out = model["outputs"][0]
        check(out["name"] == "Ail" and out["reversed"] is True
              and out["min"].get("value") == -90 and out["max"].get("value") == 95,
              f"output 1 {out}")
        check(len(model["logical_switches"]) == 1
              and model["logical_switches"][0]["func"] == "FUNC_VPOS", "logical switches")
        check(len(model["special_functions"]) == 1
              and model["special_functions"][0]["switch"]["raw"] == "SA2", "special functions")
        gv = model["global_variables"]
        check(len(gv) == 1 and gv[0]["index"] == 3 and gv[0]["name"] == "Rte"
              and gv[0]["values"][0]["value"] == 30, f"gvars {gv}")


def check_describe(radio, tag, exe, update):
    rad = f"tests/fixtures/{radio}/valid/RADIO/radio.yml"
    runs = [(rel, rad) for rel in describe_fixtures(radio)]
    # radio facts: a radio.yml with a global function and a changed trainer mapping
    runs.append((f"tests/fixtures/{radio}/valid/model-default.yml",
                 f"tests/fixtures/{radio}/describe/RADIO-describe/radio.yml"))
    for rel, rad in runs:
        name = os.path.splitext(os.path.basename(rel))[0]
        if "RADIO-describe" in rad:
            name = "radio-describe"
        where = f"{radio} {tag} describe/{name}"
        rc, out, err = run([exe, "describe", rad, rel])
        try:
            doc = json.loads(out)
        except ValueError as e:
            fail(f"{where}: output is not JSON ({e}); rc={rc} {err.strip()}")
            continue
        if doc.get("schema") != 1:
            fail(f"{where}: schema {doc.get('schema')!r} != 1")
        errors = sum(x["lint"]["errors"] for x in [doc["radio"]] + doc["models"] if x)
        if rc != (1 if errors else 0):
            fail(f"{where}: exit {rc}, expected {1 if errors else 0} ({errors} lint errors)")
        describe_semantics(radio, tag, name, doc)

        # golden (the tool version is masked so a release bump doesn't touch them)
        out = TOOL_VERSION.sub(r'\1"VERSION"', out, count=1)
        golden = os.path.join(EXP, tag, radio, "describe", name + ".json")
        if update:
            os.makedirs(os.path.dirname(golden), exist_ok=True)
            with open(golden, "w", newline="") as f:
                f.write(out)
        elif not os.path.exists(golden):
            fail(f"{where}: missing golden {os.path.relpath(golden, ROOT)}")
        else:
            with open(golden, newline="") as f:
                if f.read() != out:
                    fail(f"{where}: output differs from golden "
                         f"{os.path.relpath(golden, ROOT)} (run with --update to see)")

    rc, _, _ = run([exe, "describe"])
    if rc != 2:
        fail(f"{radio} {tag}: describe without files should exit 2 (rc={rc})")


# (radio.yml, model, scenario) relative to tests/fixtures/<radio>/ and
# tests/fixtures/simulate/
SIM_RUNS = [
    ("valid/RADIO/radio.yml", "simulate/arm.yml", "arm.json"),
    ("describe/RADIO-describe/radio.yml", "simulate/arm.yml", "trainer-add.json"),
    ("valid/RADIO/radio.yml", "valid/model-default.yml", "default.json"),
]


def check_simulate(radio, tag, exe, tmp):
    base = f"tests/fixtures/{radio}"
    for rad, model, scen in SIM_RUNS:
        where = f"{radio} {tag} simulate {scen}"
        rc, out, err = run([exe, "simulate", "--format", "json", f"{base}/{rad}", f"{base}/{model}",
                            f"tests/fixtures/simulate/{scen}"])
        if rc != 0:
            fail(f"{where}: exit {rc}: {err.strip()}")
            for s in json.loads(out or '{"scenarios": []}')["scenarios"]:
                for st in s["steps"]:
                    for c in st["checks"]:
                        if not c["ok"]:
                            print(f"    step {st['step']}: {c['check']} = {c['actual']} (expected {c['expected']})")
            continue
        doc = json.loads(out)
        if doc["tool"]["edgetx"] != tag or doc["tool"]["radio"] != radio:
            fail(f"{where}: wrong tool block {doc['tool']}")
        n = sum(len(st["checks"]) for s in doc["scenarios"] for st in s["steps"])
        if n == 0:
            fail(f"{where}: no checks ran")

    # a wrong expectation must fail, and name the check
    with open(os.path.join(FIX, "simulate", "default.json")) as f:
        scen = json.load(f)
    scen["steps"][1]["expect"]["CH3"] = 50
    bad = os.path.join(tmp, "wrong.json")
    with open(bad, "w") as f:
        json.dump(scen, f)
    rc, out, _ = run([exe, "simulate", f"{base}/valid/RADIO/radio.yml", f"{base}/valid/model-default.yml", bad])
    if rc != 1 or "CH3 = 0.0 (expected 50.0" not in out:
        fail(f"{radio} {tag} simulate: wrong expectation not reported (rc={rc})\n{out}")

    # scenario format errors are usage errors
    for broken in ('{"steps": [{"sticks": {"Foo": 1}}]}', '{"steps": [{"expect": {"XX1": 0}}]}',
                   '{"steps": [{"switches": {"SA": "sideways"}}]}', '{"steps": [', '{"step": []}'):
        with open(bad, "w") as f:
            f.write(broken)
        rc, _, _ = run([exe, "simulate", f"{base}/valid/model-default.yml", bad])
        if rc != 2:
            fail(f"{radio} {tag} simulate: scenario {broken!r} should exit 2 (rc={rc})")
    rc, _, _ = run([exe, "simulate", f"{base}/valid/model-default.yml"])
    if rc != 2:
        fail(f"{radio} {tag} simulate: no scenario should exit 2 (rc={rc})")


def check_dispatcher(bin_dir, backends):
    disp = os.path.join(bin_dir, "edgetx-lint")
    if not os.access(disp, os.X_OK):
        print("note: no dispatcher in", bin_dir, "- skipping dispatcher tests")
        return
    rc, out, _ = run([disp, "list"])
    for (radio, tag) in backends:
        if f"{radio}" not in out or tag not in out:
            fail(f"dispatcher list misses {radio} {tag}")
    for (radio, tag) in backends:
        valid = f"tests/fixtures/{radio}/valid/model-default.yml"
        rc, out, err = run([disp, "check", "--radio", radio, "--edgetx", tag, valid])
        if rc != 0 or f"EdgeTX {tag}" not in out:
            fail(f"dispatcher {radio} {tag}: rc={rc} {err.strip()}")
    rc, _, _ = run([disp, "check", "--radio", "nosuchradio", "x.yml"])
    if rc != 2:
        fail(f"dispatcher: unknown radio should exit 2 (rc={rc})")
    rc, _, _ = run([disp, "check", "x.yml"])
    if rc != 2:
        fail(f"dispatcher: missing --radio should exit 2 (rc={rc})")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--bin-dir", required=True)
    ap.add_argument("--update", action="store_true", help="rewrite golden files")
    args = ap.parse_args()

    with open(os.path.join(FIX, "expect.json")) as f:
        expect = {k: v for k, v in json.load(f).items() if not k.startswith("_")}

    backends = find_backends(args.bin_dir)
    if not backends:
        print("no backends found in", args.bin_dir)
        return 2

    caught = set()
    for (radio, tag), exe in sorted(backends.items()):
        print(f"== {radio} {tag}")
        check_fixtures(radio, tag, exe, expect, args.update, caught)
        check_cli(radio, tag, exe)
        check_describe(radio, tag, exe, args.update)
        with tempfile.TemporaryDirectory() as tmp:
            check_simulate(radio, tag, exe, tmp)

    # Every broken fixture must be expected to fail on at least one tag;
    # check_fixtures() enforces the expectation on each tag that is tested.
    for radio in sorted({r for r, _ in backends}):
        for rel in fixtures(radio):
            sub = os.path.relpath(rel, os.path.join("tests", "fixtures", radio))
            if sub.startswith("broken") and not any(expect.get(sub, {}).values()):
                fail(f"{radio} {sub}: broken fixture has no expected findings on any tag")

    check_dispatcher(args.bin_dir, backends)

    print(f"\n{len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
