#!/usr/bin/env python3
"""Regenerate the synthetic test fixtures.

Every fixture starts from EdgeTX's OWN writer output: the default model and
radio settings emitted by an EdgeTX 2.10.6 backend (`dump-default`). Broken
fixtures apply one small, deliberate text edit each. No YAML library is used
(they misread EdgeTX values such as ON/OFF), only exact string replacement on
the raw bytes, so CRLF line endings from the EdgeTX writer are preserved.
The describe/ fixtures (inputs for the `describe` tests) follow the same
rules; rich.yml inserts whole blocks copied from the 2.10.6 writer's format.

The fixtures are synthetic: nothing here comes from a real user's files.

usage: generate.py BACKEND_DIR   (dir holding edgetx-lint-<radio>-v2.10.6)
"""

import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
BASE_TAG = "v2.10.6"


def dump(backend_dir, radio, what):
    exe = os.path.join(backend_dir, f"edgetx-lint-{radio}-{BASE_TAG}")
    return subprocess.run([exe, "dump-default", what], check=True,
                          capture_output=True).stdout


def sub(data, old, new, count=1):
    old_b, new_b = old.encode(), new.encode()
    n = data.count(old_b)
    if n < count:
        raise SystemExit(f"fixture edit failed: {old!r} found {n} times")
    return data.replace(old_b, new_b, count)


def nth_sub(data, old, new, nth):
    """Replace only the nth (0-based) occurrence of old."""
    old_b = old.encode()
    pos = -1
    for _ in range(nth + 1):
        pos = data.find(old_b, pos + 1)
        if pos < 0:
            raise SystemExit(f"fixture edit failed: {old!r} occurrence {nth}")
    return data[:pos] + new.encode() + data[pos + len(old_b):]


def write(radio, sub_dir, name, data):
    d = os.path.join(HERE, radio, sub_dir)
    os.makedirs(d, exist_ok=True)
    with open(os.path.join(d, name), "wb") as f:
        f.write(data)


def remove_block(data, header, next_header):
    a = data.find(header.encode())
    b = data.find(next_header.encode(), a)
    if a < 0 or b < 0:
        raise SystemExit(f"fixture edit failed: block {header!r}")
    return data[:a] + data[b:]


def models(radio, model):
    # default model name differs per board (MODEL00 / MODEL01)
    a = model.index(b'name: "MODEL')
    name_line = model[a:model.index(b'"', a + 7) + 1].decode()

    # ---------------- valid
    write(radio, "valid", "model-default.yml", model)

    m = sub(model, name_line, 'name: "Synthetic"')
    m = nth_sub(m, "weight: 100", "weight: 75", 0)            # mix 0
    m = nth_sub(m, "weight: 100", "weight: GV2", 1)           # mix 1 GVar
    m = nth_sub(m, "offset: 0", "offset: -20", 0)             # mix 0 offset
    m = nth_sub(m, 'name: ""', 'name: "Ail"', 0)
    write(radio, "valid", "model-tuned.yml", m)

    # ---------------- broken (one problem each)
    write(radio, "broken", "typo-key.yml",
          nth_sub(model, "   weight: 100", "   wieght: 100", 1))

    write(radio, "broken", "misplaced-key.yml",
          sub(model, "displayTrims: 0", "displayTrims: 0\r\ndestCh: 2"))

    write(radio, "broken", "bad-enum.yml",
          nth_sub(model, "mltpx: ADD", "mltpx: ADDD", 2))

    write(radio, "broken", "bad-number.yml",
          sub(model, "extendedLimits: 0", "extendedLimits: yes"))

    write(radio, "broken", "out-of-range.yml",
          sub(model, "extendedLimits: 0", "extendedLimits: 3"))

    write(radio, "broken", "bad-source.yml",
          nth_sub(model, "srcRaw: I1", "srcRaw: Q9", 0))

    write(radio, "broken", "comment-line.yml",
          sub(model, "displayTrims: 0", "# trims shown on main view\r\ndisplayTrims: 0"))

    write(radio, "broken", "wrong-nesting.yml",
          sub(model, name_line, name_line + '\r\n      bitmap: "plane.png"'))

    write(radio, "broken", "duplicate-key.yml",
          sub(model, "extendedLimits: 0", "extendedLimits: 0\r\nextendedLimits: 1"))

    # Version trap: a 2.9-era file (semver < 2.11) whose mix weights are
    # numbers in the legacy GVar range (-1024 = GV1, 1023 = -GV1).
    trap = sub(model, "semver: 2.10.6", "semver: 2.9.2")
    trap = nth_sub(trap, "weight: 100", "weight: -1024", 0)
    trap = nth_sub(trap, "weight: 100", "weight: 1023", 0)
    write(radio, "broken", "legacy-gvar-weight.yml", trap)

    # Reverse trap: written by 2.11+ as a literal -1024, read by 2.10 as GV1.
    rev = sub(model, "semver: 2.10.6", "semver: 2.12.5")
    rev = nth_sub(rev, "weight: 100", "weight: -1024", 0)
    write(radio, "broken", "literal-weight-from-2.12.yml", rev)

    # EdgeTX <= 2.10 only accepts uppercase hex digits in \x escapes and
    # stops reading the file at the first lowercase one.
    write(radio, "broken", "lowercase-hex-escape.yml",
          sub(model, name_line, 'name: "Model\\x1d"'))


def crlf(text):
    return text.replace("\n", "\r\n")


def in_section(data, header, old, new, nth=0):
    """Replace the nth occurrence of old after the top-level key `header`."""
    a = data.find(("\r\n" + header).encode())
    if a < 0:
        raise SystemExit(f"fixture edit failed: section {header!r}")
    return data[:a] + nth_sub(data[a:], old, new, nth)


def describe_models(radio, model):
    """Fixtures for `describe`: what the radio LOADS, per EdgeTX version."""
    a = model.index(b'name: "MODEL')
    name_line = model[a:model.index(b'"', a + 7) + 1].decode()
    d = "describe"

    # Input (expo) weight as a GVar: 2.10 stores it in an 8-bit field
    # (GV1_SMALL encoding), 2.11+ as a source.
    write(radio, d, "expo-gvar-weight.yml",
          in_section(model, "expoData:", "weight: 100", "weight: GV3"))

    # Negated GVar in a mix offset
    write(radio, d, "mix-gvar-offset.yml",
          nth_sub(model, "offset: 0", "offset: -GV2", 0))

    # A 2.9-era file with a legacy GV1 mix weight number: <=2.10 load GV1,
    # 2.11+ read the plain number and 2.12 stores -1024 as 0.
    trap = sub(model, "semver: 2.10.6", "semver: 2.9.2")
    write(radio, d, "legacy-number-2.12.yml",
          nth_sub(trap, "weight: 100", "weight: -1024", 0))

    # Unknown key in a mix line: the radio ignores it, describe must too.
    write(radio, d, "unknown-key.yml",
          nth_sub(model, "   destCh: 1\r\n", "   destCh: 1\r\n   expoWeight: 37\r\n", 0))

    # Lowercase hex escape in mix 2's name: EdgeTX <= 2.11 stops parsing
    # there, so mixes 3 and 4 (and everything after) never load.
    write(radio, d, "parse-abort.yml",
          nth_sub(model, 'name: ""', 'name: "Ail\\x1d"', 1))

    # Start-up switch warning SB up, in the current format (switchWarning).
    write(radio, d, "switch-warning.yml",
          sub(model, "rssiSource: none\r\n",
              "switchWarning: \r\n   SB:\r\n      pos: up\r\nrssiSource: none\r\n"))

    # The same warning in the read-only legacy key a 2.9 file has
    # (switchWarningState). 2.10 loads SB up. 2.12.5's legacy reader packs
    # 3 bits per switch into its 2-bit-per-switch field, so it loads SB mid.
    leg = sub(model, "semver: 2.10.6", "semver: 2.9.2")
    write(radio, d, "legacy-switch-warning.yml",
          sub(leg, "rssiSource: none\r\n", "switchWarningState: Bu\r\nrssiSource: none\r\n"))

    # A richer valid model, every block in EdgeTX 2.10.6's own writer format
    # (round-trips byte-identically on that version).
    m = sub(model, name_line, 'name: "Rich"')
    m = sub(m, "telemetryProtocol: 0", crlf(
        "timers: \n"
        "   0:\n"
        "      start: 300\n"
        '      swtch: "SA2"\n'
        "      value: 0\n"
        "      mode: ON\n"
        "      countdownBeep: 0\n"
        "      minuteBeep: 1\n"
        "      persistent: 0\n"
        "      countdownStart: 0\n"
        "      showElapsed: 0\n"
        "      extraHaptic: 0\n"
        '      name: "Flt"\n'
        "telemetryProtocol: 0"))
    # mix 1: only with SC down, not in flight mode 1
    m = nth_sub(m, 'swtch: "NONE"', 'swtch: "SC2"', 0)
    m = nth_sub(m, "flightModes: 000000000", "flightModes: 010000000", 0)
    m = nth_sub(m, 'name: ""', 'name: "Ail"', 0)
    m = sub(m, "expoData: ", crlf(
        "limitData: \n"
        "   0:\n"
        "      min: 100\n"
        "      max: -50\n"
        "      ppmCenter: 0\n"
        "      offset: 0\n"
        "      symetrical: 0\n"
        "      revert: 1\n"
        "      curve: 0\n"
        '      name: "Ail"\n'
        "expoData: "))
    m = in_section(m, "expoData:", 'name: ""', 'name: "Low"')
    gv0 = "".join(f"         {i}:\n            val: {30 if i == 2 else 0}\n"
                  for i in range(9))
    m = sub(m, "thrTraceSrc: Thr", crlf(
        "logicalSw: \n"
        "   0:\n"
        "      func: FUNC_VPOS\n"
        '      def: "I2,50"\n'
        '      andsw: "NONE"\n'
        "      delay: 0\n"
        "      duration: 0\n"
        "customFn: \n"
        "   0:\n"
        '      swtch: "SA2"\n'
        "      func: HAPTIC\n"
        '      def: "1,1,1x"\n'
        "flightModeData: \n"
        "   0:\n"
        '      name: ""\n'
        '      swtch: "NONE"\n'
        "      fadeIn: 0\n"
        "      fadeOut: 0\n"
        "      gvars: \n" + gv0 +
        "   1:\n"
        '      name: "Launch"\n'
        '      swtch: "SB0"\n'
        "      fadeIn: 5\n"
        "      fadeOut: 0\n"
        "thrTraceSrc: Thr\n"
        "gvars: \n"
        "   2:\n"
        '      name: "Rte"\n'
        "      min: 0\n"
        "      max: 0\n"
        "      popup: 0\n"
        "      prec: 0\n"
        "      unit: 0"))
    write(radio, d, "rich.yml", m)


def simulate_models(radio, model):
    """Input for the `simulate` tests: the default model plus arming logic in
    the standard-plane style (CH3: MAX -100, then Thr REPL while L1), a timer
    that runs while armed above idle, sounds on arm/disarm and trainer on SC
    down. SA, SB and SC exist on every radio; SA is 2-position on the Pocket,
    so the scenarios only use SA up/down. Blocks in 2.10.6's writer format."""
    d = "simulate"
    m = sub(model, 'name: ""', 'name: "Arm"')
    ch3 = " -\r\n   weight: 100\r\n   destCh: 2\r\n"
    cut = crlf(
        " -\n"
        "   weight: -100\n"
        "   destCh: 2\n"
        "   srcRaw: MAX\n"
        "   carryTrim: 0\n"
        "   mixWarn: 0\n"
        "   mltpx: ADD\n"
        "   speedPrec: 0\n"
        "   offset: 0\n"
        '   swtch: "NONE"\n'
        "   flightModes: 000000000\n"
        "   delayUp: 0\n"
        "   delayDown: 0\n"
        "   speedUp: 0\n"
        "   speedDown: 0\n"
        '   name: "Cut"\n')
    m = sub(m, ch3, cut + ch3)
    i = m.find(ch3.encode())
    tail = m[i:]
    tail = sub(tail, "   mltpx: ADD", "   mltpx: REPL")
    tail = sub(tail, '   swtch: "NONE"', '   swtch: "L1"')
    m = m[:i] + tail
    m = sub(m, "telemetryProtocol: 0", crlf(
        "timers: \n"
        "   0:\n"
        "      start: 300\n"
        '      swtch: "L3"\n'
        "      value: 0\n"
        "      mode: ON\n"
        "      countdownBeep: 0\n"
        "      minuteBeep: 1\n"
        "      persistent: 0\n"
        "      countdownStart: 0\n"
        "      showElapsed: 0\n"
        "      extraHaptic: 0\n"
        '      name: ""\n'
        "telemetryProtocol: 0"))
    m = sub(m, "thrTraceSrc: Thr", crlf(
        "logicalSw: \n"
        "   0:\n"
        "      func: FUNC_STICKY\n"
        '      def: "L2,SA0"\n'
        '      andsw: "NONE"\n'
        "      delay: 0\n"
        "      duration: 0\n"
        "   1:\n"
        "      func: FUNC_EDGE\n"
        '      def: "SA0,0,-"\n'
        '      andsw: "NONE"\n'
        "      delay: 0\n"
        "      duration: 0\n"
        "   2:\n"
        "      func: FUNC_VPOS\n"
        '      def: "ch(2),-95"\n'
        '      andsw: "NONE"\n'
        "      delay: 0\n"
        "      duration: 0\n"
        "customFn: \n"
        "   0:\n"
        '      swtch: "L1"\n'
        "      func: PLAY_TRACK\n"
        '      def: "armed,1,1x"\n'
        "   1:\n"
        '      swtch: "!L1"\n'
        "      func: PLAY_TRACK\n"
        '      def: "disarm,1,!1x"\n'
        "   2:\n"
        '      swtch: "SC2"\n'
        "      func: TRAINER\n"
        '      def: "sticks,1"\n'
        "thrTraceSrc: Thr"))
    write(radio, d, "arm.yml", m)


def screens_model(radio, model):
    """describe/screens.yml: one telemetry sensor (slot 1, VFAS) and screen
    content that points at it by position (tele(0)) and at an empty slot
    (tele(5)), plus a radio source. TX16S: main-view widgets and the top bar;
    Pocket: a VALUES and a BARS telemetry screen. Blocks in 2.10.6's writer
    format (the sensor block as that writer emits it)."""
    m = sub(model, 'name: ""', 'name: "Scr"')  # first name: mixData[0] (max 6)
    m = sub(m, "potsWarnEnabled: 0\r\n", "potsWarnEnabled: 0\r\n" + crlf(
        "telemetrySensors: \n"
        "   0:\n"
        "      id1: \n"
        "         id: 513\n"
        "      id2: \n"
        "         instance: 1\n"
        '      label: "VFAS"\n'
        "      subId: 0\n"
        "      type: TYPE_CUSTOM\n"
        "      unit: 1\n"
        "      prec: 2\n"
        "      autoOffset: 0\n"
        "      filter: 0\n"
        "      logs: 0\n"
        "      persistent: 0\n"
        "      onlyPositive: 0\n"
        "      cfg: \n"
        "         custom: \n"
        "            ratio: 0\n"
        "            offset: 0\n"))

    def value_widget(ind, n, src):
        p = " " * ind
        return (f"{p}{n}:\n{p}   widgetName: \"Value\"\n{p}   widgetData: \n"
                f"{p}      options: \n{p}         0:\n{p}            type: Source\n"
                f"{p}            value: \n{p}               source: {src}\n")

    if b"screenData:" in m:
        m = sub(m, '      LayoutId: "Layout2P1"\r\n      layoutData: \r\n', crlf(
            '      LayoutId: "Layout2P1"\n      layoutData: \n         zones: \n'
            + value_widget(12, 0, "tele(0)") + value_widget(12, 1, "tele(5)")))
        m = sub(m, "view: 0\r\n", crlf(
            "topbarData: \n   zones: \n" + value_widget(6, 0, "TX_VOLTAGE") + "view: 0\n"))
    else:
        m = sub(m, "view: 0\r\n", crlf(
            "screens: \n"
            "   0:\n"
            "      type: VALUES\n"
            "      u: \n"
            "         lines: \n"
            "            0:\n"
            "               sources: \n"
            "                  0:\n"
            "                     val: tele(0)\n"
            "                  1:\n"
            "                     val: TX_VOLTAGE\n"
            "   1:\n"
            "      type: BARS\n"
            "      u: \n"
            "         bars: \n"
            "            0:\n"
            "               source: tele(0)\n"
            "               barMin: 0\n"
            "               barMax: 100\n"
            "view: 0\n"))
    write(radio, "describe", "screens.yml", m)


def radios(radio, rad):
    rad = sub(rad, "manuallyEdited: 0", "manuallyEdited: 0")  # sanity
    os.makedirs(os.path.join(HERE, radio, "valid", "RADIO"), exist_ok=True)
    os.makedirs(os.path.join(HERE, radio, "broken", "RADIO-checksum"), exist_ok=True)
    os.makedirs(os.path.join(HERE, radio, "broken", "RADIO-typo"), exist_ok=True)

    if b"flexSwitches:" in rad:
        # 2.10 writes inactive flex switch channels that 2.12 drops; keep the
        # valid fixture valid for both versions.
        rad = remove_block(rad, "flexSwitches:", "currModelFilename:")
    write(radio, "valid/RADIO", "radio.yml", rad)

    # A hand edit without fixing the checksum and without manuallyEdited
    bad = b"checksum: 12345\r\n" + sub(rad, "ppmunit: 0", "ppmunit: 1")
    write(radio, "broken/RADIO-checksum", "radio.yml", bad)

    write(radio, "broken/RADIO-typo", "radio.yml",
          sub(rad, "ppmunit: 0", "ppmUnit: 0"))

    # manuallyEdited set while the checksum check passes (no checksum line):
    # EdgeTX <= 2.11.8 and 2.12.0-2.12.5 write a bad checksum on the next save
    # and reset the radio settings on the boot after (EdgeTX #8093).
    os.makedirs(os.path.join(HERE, radio, "broken", "RADIO-manually-edited"), exist_ok=True)
    write(radio, "broken/RADIO-manually-edited", "radio.yml",
          sub(rad, "manuallyEdited: 0", "manuallyEdited: 1"))


def describe_radio(radio, valid_radio):
    """Radio settings for `describe`'s radio facts: a global function,
    trainer mapping Option D style (Ele/Ail ADD 70 %, Rud/Thr OFF) and a
    15 min inactivity alarm. Edits on the valid radio.yml (no checksum line)."""
    r = sub(valid_radio, "inactivityTimer: 10", "inactivityTimer: 15")
    for n, mode, w in (("0", "OFF", 100), ("1", "ADD", 70), ("2", "OFF", 100), ("3", "ADD", 70)):
        a = "      %s:\r\n         srcChn: %s\r\n         mode: REPL\r\n         studWeight: 100\r\n" % (n, n)
        r = sub(r, a, a.replace("mode: REPL", "mode: " + mode).replace("studWeight: 100", "studWeight: %d" % w))
    r = sub(r, "switchConfig: \r\n", "customFn: \r\n   0:\r\n      swtch: \"ON\"\r\n      func: VOLUME\r\n"
            "      def: \"P1,1\"\r\nswitchConfig: \r\n")
    write(radio, "describe/RADIO-describe", "radio.yml", r)


def telemetry_model(radio, model):
    """describe/telemetry.yml: sensor details and EdgeTX's own discovery
    decode. Internal Multi module on DSM (Spektrum telemetry) and four
    sensors: a known id with its default name (Erpm, 0x2000), a known id
    renamed (0x2002, EVIN by default), an id EdgeTX's Spektrum table doesn't
    know (0x7B00, logging off) and a calculated cell sensor on slot 2. Ids
    are Spektrum protocol constants (EdgeTX telemetry/spektrum.cpp), labels
    are made up. Blocks in 2.10.6's writer format (round-trip identical)."""
    def sensor(i, ident, label, unit, prec, logs, cfg, typ="TYPE_CUSTOM", id2="instance: 0"):
        return (f"   {i}:\n      id1: \n         {ident}\n      id2: \n         {id2}\n"
                f'      label: "{label}"\n      subId: 0\n      type: {typ}\n'
                f"      unit: {unit}\n      prec: {prec}\n      autoOffset: 0\n      filter: 0\n"
                f"      logs: {logs}\n      persistent: 0\n      onlyPositive: 0\n      cfg: \n{cfg}")

    def custom(r, o):
        return f"         custom: \n            ratio: {r}\n            offset: {o}\n"

    m = sub(model, 'name: ""', 'name: "Tel"')  # first name: mixData[0]
    m = sub(m, "jitterFilter: GLOBAL\r\n", "jitterFilter: GLOBAL\r\n" + crlf(
        "moduleData: \n"
        "   0:\n"
        "      type: TYPE_MULTIMODULE\n"
        "      subType: 6,3\n"
        "      channelsStart: 0\n"
        "      channelsCount: 8\n"
        "      failsafeMode: NOT_SET\n"
        "      mod: \n"
        "         multi: \n"
        "            disableTelemetry: 0\n"
        "            disableMapping: 0\n"
        "            autoBindMode: 0\n"
        "            lowPowerMode: 0\n"
        "            receiverTelemetryOff: 0\n"
        "            receiverHigherChannels: 0\n"
        "            optionValue: 0\n"))
    m = sub(m, "potsWarnEnabled: 0\r\n", "potsWarnEnabled: 0\r\n" + crlf(
        "telemetrySensors: \n"
        + sensor(0, "id: 8192", "Erpm", 18, 0, 1, custom(1, 1))
        + sensor(1, "id: 8194", "Pack", 1, 2, 1, custom(0, 0))
        + sensor(2, "id: 31488", "7B00", 0, 0, 0, custom(0, 0))
        + sensor(3, "id: 0", "Cell", 1, 2, 1,
                 "         cell: \n            source: 2\n            index: 0\n",
                 typ="TYPE_CALCULATED", id2="formula: FORMULA_CELL")))
    write(radio, "describe", "telemetry.yml", m)


def trims_model(radio, model):
    """describe/trims.yml: what each trim acts on. Starts from the default
    model (CH1..CH4 = I0..I3 = Rud, Ele, Thr, Ail) and:
    - input 1 (Rud): trim off; input 4 (Ail): uses the Rud trim, so the Rud
      trim moves CH4 and the Ail trim moves nothing;
    - mix CH2 (Ele): trim not included, so the Ele trim moves nothing in FM0;
    - CH3: MAX -100, then Thr REPL while L1 (the throttle trim acts only
      with L1 on); throttle trim idle-only, extended trims, coarse step;
    - FM1 (SB down): Rud trim used as a 3-position switch, Thr trim its own
      (value 10); FM2 (SC down): Ele trim = FM0's plus its own (value 5);
      FM3: a name and no switch (never active).
    Blocks in 2.10.6's writer format (round-trip identical)."""
    a = model.index(b'name: "MODEL')
    m = sub(model, model[a:model.index(b'"', a + 7) + 1].decode(), 'name: "Trims"')
    m = sub(m, "thrTrim: 0", "thrTrim: 1")
    m = sub(m, "trimInc: 0", "trimInc: 2")
    m = sub(m, "extendedTrims: 0", "extendedTrims: 1")
    m = in_section(m, "mixData:", "carryTrim: 0", "carryTrim: 1", 1)
    ch3 = " -\r\n   weight: 100\r\n   destCh: 2\r\n"
    cut = crlf(
        " -\n"
        "   weight: -100\n"
        "   destCh: 2\n"
        "   srcRaw: MAX\n"
        "   carryTrim: 0\n"
        "   mixWarn: 0\n"
        "   mltpx: ADD\n"
        "   speedPrec: 0\n"
        "   offset: 0\n"
        '   swtch: "NONE"\n'
        "   flightModes: 000000000\n"
        "   delayUp: 0\n"
        "   delayDown: 0\n"
        "   speedUp: 0\n"
        "   speedDown: 0\n"
        '   name: "Cut"\n')
    m = sub(m, ch3, cut + ch3)
    i = m.find(ch3.encode())
    tail = m[i:]
    tail = sub(tail, "   mltpx: ADD", "   mltpx: REPL")
    tail = sub(tail, '   swtch: "NONE"', '   swtch: "L1"')
    m = m[:i] + tail
    m = in_section(m, "expoData:", "trimSource: 0", "trimSource: 1", 0)
    m = in_section(m, "expoData:", "trimSource: 0", "trimSource: -1", 2)
    m = sub(m, "thrTraceSrc: Thr", crlf(
        "logicalSw: \n"
        "   0:\n"
        "      func: FUNC_VPOS\n"
        '      def: "I2,50"\n'
        '      andsw: "NONE"\n'
        "      delay: 0\n"
        "      duration: 0\n"
        "flightModeData: \n"
        "   1:\n"
        "      trim: \n"
        "         0:\n"
        "            value: 0\n"
        "            mode: 18\n"
        "         2:\n"
        "            value: 10\n"
        "            mode: 2\n"
        '      name: "Slow"\n'
        '      swtch: "SB2"\n'
        "      fadeIn: 0\n"
        "      fadeOut: 0\n"
        "   2:\n"
        "      trim: \n"
        "         1:\n"
        "            value: 5\n"
        "            mode: 1\n"
        '      name: "Fast"\n'
        '      swtch: "SC2"\n'
        "      fadeIn: 0\n"
        "      fadeOut: 0\n"
        "   3:\n"
        '      name: "Spare"\n'
        '      swtch: "NONE"\n'
        "      fadeIn: 0\n"
        "      fadeOut: 0\n"
        "thrTraceSrc: Thr"))
    write(radio, "describe", "trims.yml", m)


def curves_model(radio, model):
    """describe/curves.yml: three curves and a mix line that uses one.
    Curve 1 "ThN": standard, 5 points (a heli throttle curve); curve 2 "C2":
    custom, 4 points, smooth (x of the inner points stored after the y);
    curve 3: standard, 3 points, no name (used because its points aren't 0).
    Mix CH1 uses curve 1. Blocks in 2.10.6's writer format (round-trip
    identical)."""
    a = model.index(b'name: "MODEL')
    m = sub(model, model[a:model.index(b'"', a + 7) + 1].decode(), 'name: "Curves"')
    m = in_section(m, "mixData:", "   flightModes: 000000000\r\n", crlf(
        "   flightModes: 000000000\n"
        "   curve: \n"
        "      type: 3\n"
        "      value: 1\n"), 0)
    pts = [-100, 30, 30, 30, 30, -100, -20, 40, 100, -50, 20, 50, -50, 75]
    blk = ("curves: \n"
           "   0:\n      type: 0\n      smooth: 0\n      points: 0\n      name: \"ThN\"\n"
           "   1:\n      type: 1\n      smooth: 1\n      points: -1\n      name: \"C2\"\n"
           "   2:\n      type: 0\n      smooth: 0\n      points: -2\n      name: \"\"\n"
           "points: \n" + "".join("   %d:\n      val: %d\n" % (i, v) for i, v in enumerate(pts)))
    m = sub(m, "thrTraceSrc: Thr", crlf(blk) + "thrTraceSrc: Thr")
    write(radio, "describe", "curves.yml", m)


def main():
    if len(sys.argv) != 2:
        raise SystemExit(__doc__)
    backend_dir = sys.argv[1]
    for radio in ("tx16s", "pocket"):
        models(radio, dump(backend_dir, radio, "model"))
        describe_models(radio, dump(backend_dir, radio, "model"))
        simulate_models(radio, dump(backend_dir, radio, "model"))
        screens_model(radio, dump(backend_dir, radio, "model"))
        telemetry_model(radio, dump(backend_dir, radio, "model"))
        trims_model(radio, dump(backend_dir, radio, "model"))
        curves_model(radio, dump(backend_dir, radio, "model"))
        radios(radio, dump(backend_dir, radio, "radio"))
        with open(os.path.join(HERE, radio, "valid", "RADIO", "radio.yml"), "rb") as f:
            describe_radio(radio, f.read())


if __name__ == "__main__":
    main()
