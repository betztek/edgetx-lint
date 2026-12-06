#!/usr/bin/env python3
"""Print browser comparison cases for wasm/compare.js, one JSON array of
backend arguments per line, with absolute paths: every command
tests/run_tests.py runs on the fixtures that reads only files (dump-default,
check, roundtrip, describe, simulate).

usage: python3 wasm/cases.py RADIO > cases
"""
import json
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tests"))
import run_tests as rt  # noqa: E402

radio = sys.argv[1]
a = lambda rel: os.path.join(rt.ROOT, rel)  # noqa: E731
out = [["dump-default", "model"], ["dump-default", "radio"]]
for rel in rt.fixtures(radio):
    out += [["check", "--format", "json", a(rel)], ["roundtrip", a(rel)]]
rad = a(f"tests/fixtures/{radio}/valid/RADIO/radio.yml")
for rel in rt.describe_fixtures(radio):
    out.append(["describe", rad, a(rel)])
out.append(["describe", a(f"tests/fixtures/{radio}/describe/RADIO-describe/radio.yml"),
            a(f"tests/fixtures/{radio}/valid/model-default.yml")])
for r, model, scen in rt.SIM_RUNS:
    out.append(["simulate", "--format", "json", a(f"tests/fixtures/{radio}/{r}"),
                a(f"tests/fixtures/{radio}/{model}"), a(f"tests/fixtures/simulate/{scen}")])
for c in out:
    print(json.dumps(c))
