// edgetx-lint: `simulate` - run EdgeTX's own mixer on a loaded model and check
// a scenario's expectations.
//
// The model and radio settings are loaded with EdgeTX's own loader (via
// lintFile(), like describe), then prepared with the same calls EdgeTX's
// postModelLoad() makes for the mixer (flightReset, customFunctionsReset,
// logicalSwitchesInit, restoreTimers, loadCurves). The UI, audio output,
// RF modules and Lua are not run.
//
// Time advances in 10 ms mixer cycles, each doing what the radio's mixer task
// does every 10 ms: read switches (getSwitchesPosition), evalMixes(1) (inputs,
// mixes, logical switches, special/global functions, limits), then
// doMixerPeriodicUpdates() (timers, logical switch timers). Sticks and pots
// are set the way EdgeTX's gtests set them (anaSetFiltered: calibrated
// values), switches with simuSetSwitch(), trainer input with trainerInput[]
// plus the validity timer that per10ms() counts down, telemetry with
// TelemetryItem::setValue(). Outputs are read from channelOutputs[].
//
// Nothing in EdgeTX is modified.

#include "simulate.h"

#include <cmath>
#include <cstring>
#include <fstream>
#include <map>
#include <set>
#include <sstream>

#include "json.h"
#include "linter.h"

#include "etx.h"
#include "hal/adc_driver.h"
#include "hal/switch_driver.h"
#include "switches.h"
#include "analogs.h"

void simuSetSwitch(uint8_t swtch, int8_t state);  // targets/simu/switch_driver.cpp
extern void anaResetFiltered();
extern void anaSetFiltered(uint8_t chan, uint16_t val);
extern volatile uint32_t g_tmr10ms;

namespace {

// ---------------------------------------------------------------- names

std::string norm(const char* s)
{
  std::string o;
  for (const unsigned char* p = (const unsigned char*)s; p && *p; ++p)
    if (*p > ' ' && *p < 0x7f) o += (char)tolower(*p);
  return o;
}

std::string lowerStr(std::string s)
{
  for (auto& c : s) c = (char)tolower((unsigned char)c);
  return s;
}

// logical stick index (EdgeTX channel order: Rud, Ele, Thr, Ail), or -1
int stickIndex(const std::string& name)
{
  static const char* en[] = {"rud", "ele", "thr", "ail"};
  std::string n = lowerStr(name);
  for (int i = 0; i < 4; ++i) {
    if (n == en[i] || n == norm(getMainControlLabel(i))) return i;
  }
  return -1;
}

int potIndex(const std::string& name)
{
  std::string n = lowerStr(name);
  for (int i = 0; i < adcGetMaxInputs(ADC_INPUT_FLEX); ++i) {
    if (n == norm(analogGetCanonicalName(ADC_INPUT_FLEX, i))) return i;
    const char* l = getPotLabel(i);
    if (l && *l && n == norm(l)) return i;
  }
  return -1;
}

int switchIndex(const std::string& name)
{
  std::string n = lowerStr(name);
  for (int i = 0; i < switchGetMaxSwitches(); ++i) {
    char buf[32] = {0};
    getSwitchName(buf, i);
    if (n == norm(buf)) return i;
  }
  return -1;
}

int sensorIndex(const std::string& label)
{
  for (int i = 0; i < MAX_TELEMETRY_SENSORS; ++i) {
    std::string l(g_model.telemetrySensors[i].label,
                  strnlen(g_model.telemetrySensors[i].label, TELEM_LABEL_LEN));
    if (!l.empty() && l == label) return i;
  }
  return -1;
}

// "CH3" -> 2, "L1" -> 0 ... ; -1 if not that prefix + number in [1, max]
int prefixed(const std::string& k, const char* prefix, int max)
{
  size_t n = strlen(prefix);
  if (k.size() <= n || strncasecmp(k.c_str(), prefix, n) != 0) return -1;
  for (size_t i = n; i < k.size(); ++i)
    if (!isdigit((unsigned char)k[i])) return -1;
  int v = atoi(k.c_str() + n);
  return v >= 1 && v <= max ? v - 1 : -1;
}

double pct(int v) { return v * 100.0 / RESX; }
int fromPct(double p) { return (int)lround(p * RESX / 100.0); }

std::string fmt(double v)
{
  char b[32];
  snprintf(b, sizeof(b), "%.1f", v);
  if (!strcmp(b, "-0.0")) return "0.0";
  return b;
}

// ---------------------------------------------------------------- state

struct Sim {
  bool trainerOn = false;
  int16_t trainer[MAX_TRAINER_CHANNELS] = {0};
  bool telemetryOn = false;          // telemetry link up
  std::map<int, int32_t> telemetry;  // sensor index -> raw value
  std::set<int> firedSF;             // model SF indexes fired during the step
  std::set<int> firedGF;
  uint32_t ticks = 0;
};

Sim S;

// one 10 ms mixer cycle
void tick()
{
  g_tmr10ms++;
  S.ticks++;
  if (S.trainerOn) {
    for (int i = 0; i < MAX_TRAINER_CHANNELS; ++i) trainerInput[i] = S.trainer[i];
    trainerResetTimer();
  }
  trainerDecTimer();  // as per10ms(): input times out 1 s after the last frame
  // a receiver sending telemetry keeps telemetryStreaming up (each protocol
  // parser resets it per frame; telemetryWakeup() counts it down)
  if (S.telemetryOn) telemetryStreaming = TELEMETRY_TIMEOUT10ms;
  else if (telemetryStreaming) telemetryStreaming--;
  for (auto& t : S.telemetry) {
    TelemetrySensor& sn = g_model.telemetrySensors[t.first];
    telemetryItems[t.first].setValue(sn, t.second, sn.unit, sn.prec);
  }

  getSwitchesPosition(!s_mixer_first_run_done);
  evalMixes(1);
  doMixerPeriodicUpdates();

  // A sound/haptic special function plays in this cycle when EdgeTX's own
  // isRepeatDelayElapsed() returned true: it then stamps lastFunctionTime
  // with the current time. The one case where it stamps without playing is
  // "!1x" (no play at start) inside the start-up silence period.
  tmr10ms_t now = get_tmr10ms();
  auto scan = [&](const CustomFunctionData* fns, CustomFunctionsContext& ctx, std::set<int>& fired) {
    for (int i = 0; i < MAX_SPECIAL_FUNCTIONS; ++i) {
      const CustomFunctionData* cfn = &fns[i];
      if (!CFN_SWITCH(cfn)) continue;
      if (ctx.lastFunctionTime[i] != now) continue;
      if (!IS_SILENCE_PERIOD_ELAPSED() && CFN_PLAY_REPEAT(cfn) == CFN_PLAY_REPEAT_NOSTART) continue;
      fired.insert(i);
    }
  };
  scan(g_model.customFn, modelFunctionsContext, S.firedSF);
  scan(g_eeGeneral.customFn, globalFunctionsContext, S.firedGF);
}

// power-on: the model has just been loaded (what postModelLoad() does for
// the mixer), sticks/switches already in their start positions
void powerOn()
{
  memset(channelOutputs, 0, sizeof(channelOutputs));
  memset(chans, 0, sizeof(chans));
  memset(ex_chans, 0, sizeof(ex_chans));
  memset(act, 0, sizeof(act));
  memset(mixState, 0, sizeof(mixState));
  memset(trainerInput, 0, sizeof(trainerInput));
  trainerSetTimer(0);
  mixerCurrentFlightMode = 0;
  lastFlightMode = 255;

  flightReset(false);  // timers, telemetry, s_mixer_first_run_done, silence period, LS
  customFunctionsReset();
#if ETX_VERSION_NUM >= 21100
  logicalSwitchesInit(false);  // persistent sticky switches
#endif
  restoreTimers();
  for (int i = 0; i < MAX_TELEMETRY_SENSORS; i++) {
    TelemetrySensor& sensor = g_model.telemetrySensors[i];
    if (sensor.type == TELEM_TYPE_CALCULATED && sensor.persistent) {
      telemetryItems[i].value = sensor.persistentValue;
      telemetryItems[i].timeout = 0;
    } else {
      telemetryItems[i].timeout = TELEMETRY_SENSOR_TIMEOUT_UNAVAILABLE;
    }
  }
  loadCurves();
}

// ---------------------------------------------------------------- scenario

struct Ctx {
  std::string file;
  std::vector<std::string> errors;  // scenario format errors
  void err(const std::string& where, const std::string& m) { errors.push_back(where + ": " + m); }
};

bool num(const J* v, double& out)
{
  if (!v || v->t != J::Num) return false;
  out = jnum(*v);
  return true;
}

// apply a state object (sticks, pots, switches, trainer, telemetry)
void applyState(const J& st, Ctx& c, const std::string& where)
{
  for (auto& kv : st.kv) {
    const std::string& k = kv.first;
    const J& v = kv.second;
    if (k == "sticks" || k == "pots") {
      if (v.t != J::Obj) { c.err(where, k + " must be an object"); continue; }
      for (auto& p : v.kv) {
        double x;
        if (!num(&p.second, x) || x < -100 || x > 100) {
          c.err(where, k + "." + p.first + " must be a number -100..100");
          continue;
        }
        int idx;
        if (k == "sticks") {
          idx = stickIndex(p.first);
          if (idx < 0) { c.err(where, "unknown stick '" + p.first + "' (Rud, Ele, Thr, Ail)"); continue; }
          anaSetFiltered(inputMappingConvertMode(idx), (uint16_t)fromPct(x));
        } else {
          idx = potIndex(p.first);
          if (idx < 0) { c.err(where, "unknown pot/slider '" + p.first + "'"); continue; }
          anaSetFiltered(adcGetInputOffset(ADC_INPUT_FLEX) + idx, (uint16_t)fromPct(x));
        }
      }
    } else if (k == "switches") {
      if (v.t != J::Obj) { c.err(where, "switches must be an object"); continue; }
      for (auto& p : v.kv) {
        int idx = switchIndex(p.first);
        if (idx < 0) { c.err(where, "unknown switch '" + p.first + "'"); continue; }
        std::string pos = p.second.t == J::Str ? lowerStr(p.second.s) : "";
        int8_t s;
        if (pos == "up" || pos == "released") s = -1;
        else if (pos == "mid" || pos == "middle") s = 0;
        else if (pos == "down" || pos == "pressed") s = 1;
        else { c.err(where, "switch " + p.first + ": position must be up, mid or down"); continue; }
#if defined(SWITCH_CONFIG)
        int type = SWITCH_CONFIG(idx);
#else
        int type = g_model.getSwitchType(idx);
#endif
        if (type == SWITCH_NONE) { c.err(where, "switch " + p.first + " is not fitted (radio settings: none)"); continue; }
        if (s == 0 && type != SWITCH_3POS) { c.err(where, "switch " + p.first + " has no middle position"); continue; }
        simuSetSwitch(idx, s);
      }
    } else if (k == "trainer") {
      if (v.t == J::Bool && !v.b) { S.trainerOn = false; continue; }
      if (v.t != J::Obj) { c.err(where, "trainer must be an object or false"); continue; }
      S.trainerOn = true;
      for (auto& p : v.kv) {
        int ch = prefixed(p.first, "CH", MAX_TRAINER_CHANNELS);
        double x;
        if (ch < 0 || !num(&p.second, x) || x < -100 || x > 100) {
          c.err(where, "trainer." + p.first + ": expected CH1..CH" +
                           std::to_string(MAX_TRAINER_CHANNELS) + " with -100..100");
          continue;
        }
        // trainer input is +-512 for +-100 % (evalInputs: * studWeight / 50)
        S.trainer[ch] = (int16_t)lround(x * 512 / 100.0);
      }
    } else if (k == "telemetry") {
      if (v.t == J::Bool && !v.b) {  // link lost: values stop arriving
        S.telemetryOn = false;
        S.telemetry.clear();
        continue;
      }
      if (v.t != J::Obj) { c.err(where, "telemetry must be an object or false"); continue; }
      S.telemetryOn = true;
      for (auto& p : v.kv) {
        int idx = sensorIndex(p.first);
        double x;
        if (idx < 0) { c.err(where, "no telemetry sensor labelled '" + p.first + "' in the model"); continue; }
        if (p.second.t == J::Null) { S.telemetry.erase(idx); telemetryItems[idx].clear(); continue; }
        if (!num(&p.second, x)) { c.err(where, "telemetry." + p.first + " must be a number or null"); continue; }
        int prec = g_model.telemetrySensors[idx].prec;
        S.telemetry[idx] = (int32_t)lround(x * pow(10, prec));
      }
    } else if (k != "note" && k != "wait" && k != "expect") {
      c.err(where, "unknown key '" + k + "'");
    }
  }
}

struct Check {
  std::string what, expected, actual;
  bool ok;
};

std::string onOff(bool b) { return b ? "on" : "off"; }

void checkExpect(const J& ex, Ctx& c, const std::string& where, std::vector<Check>& out,
                 const tmrval_t* timerBefore)
{
  if (ex.t != J::Obj) { c.err(where, "expect must be an object"); return; }
  for (auto& kv : ex.kv) {
    const std::string& k = kv.first;
    const J& v = kv.second;
    int i;
    if ((i = prefixed(k, "CH", MAX_OUTPUT_CHANNELS)) >= 0) {
      double actual = pct(channelOutputs[i]);
      double lo, hi, x, tol = 1.0;
      std::string exp;
      if (num(&v, x)) { lo = x - tol; hi = x + tol; exp = fmt(x) + " ±" + fmt(tol); }
      else if (v.t == J::Obj && num(jget(v, "value"), x)) {
        num(jget(v, "tol"), tol);
        lo = x - tol; hi = x + tol; exp = fmt(x) + " ±" + fmt(tol);
      } else if (v.t == J::Obj && (jget(v, "min") || jget(v, "max"))) {
        lo = -1e9; hi = 1e9;
        if (jget(v, "min") && !num(jget(v, "min"), lo)) { c.err(where, k + ".min must be a number"); continue; }
        if (jget(v, "max") && !num(jget(v, "max"), hi)) { c.err(where, k + ".max must be a number"); continue; }
        exp = jget(v, "min") && jget(v, "max") ? fmt(lo) + ".." + fmt(hi)
              : jget(v, "min") ? ">= " + fmt(lo) : "<= " + fmt(hi);
      } else { c.err(where, k + ": expected a number, {value, tol} or {min, max}"); continue; }
      std::string nm(g_model.limitData[i].name, strnlen(g_model.limitData[i].name, LEN_CHANNEL_NAME));
      out.push_back({k + (nm.empty() || lowerStr(nm) == lowerStr(k) ? "" : " " + nm), exp, fmt(actual), actual >= lo - 1e-9 && actual <= hi + 1e-9});
    } else if ((i = prefixed(k, "L", MAX_LOGICAL_SWITCHES)) >= 0) {
      if (v.t != J::Bool) { c.err(where, k + " must be true or false"); continue; }
      bool a = getSwitch(SWSRC_FIRST_LOGICAL_SWITCH + i);
      out.push_back({k, onOff(v.b), onOff(a), a == v.b});
    } else if ((i = prefixed(k, "SF", MAX_SPECIAL_FUNCTIONS)) >= 0 ||
               (i = prefixed(k, "GF", MAX_SPECIAL_FUNCTIONS)) >= 0) {
      if (v.t != J::Bool) { c.err(where, k + " must be true or false (switch active)"); continue; }
      bool g = toupper(k[0]) == 'G';
      auto& ctx = g ? globalFunctionsContext : modelFunctionsContext;
      bool a = ctx.activeSwitches & ((MASK_CFN_TYPE)1 << i);
      out.push_back({k + " active", onOff(v.b), onOff(a), a == v.b});
    } else if ((i = prefixed(k, "T", TIMERS)) >= 0) {
      if (v.t != J::Obj) { c.err(where, k + " must be an object {running, value}"); continue; }
      for (auto& p : v.kv) {
        if (p.first == "running") {
          if (p.second.t != J::Bool) { c.err(where, k + ".running must be true or false"); continue; }
          bool a = timersStates[i].val != timerBefore[i];
          out.push_back({k + " running", p.second.b ? "yes" : "no", a ? "yes" : "no", a == p.second.b});
        } else if (p.first == "value") {
          double x;
          if (!num(&p.second, x)) { c.err(where, k + ".value must be seconds"); continue; }
          long a = timersStates[i].val;
          out.push_back({k + " value", std::to_string((long)x) + " s", std::to_string(a) + " s", a == (long)x});
        } else c.err(where, k + ": unknown key '" + p.first + "' (running, value)");
      }
    } else if (k == "fired" || k == "fired_global") {
      if (v.t != J::Arr) { c.err(where, k + " must be a list like [\"SF2\"]"); continue; }
      bool g = k == "fired_global";
      std::set<int> want;
      std::string exp, act;
      for (auto& e : v.a) {
        int n = e.t == J::Str ? prefixed(e.s, g ? "GF" : "SF", MAX_SPECIAL_FUNCTIONS) : -1;
        if (n < 0) { c.err(where, k + ": bad entry"); continue; }
        want.insert(n);
      }
      auto& got = g ? S.firedGF : S.firedSF;
      for (int n : want) exp += (exp.empty() ? "" : ",") + std::string(g ? "GF" : "SF") + std::to_string(n + 1);
      for (int n : got) act += (act.empty() ? "" : ",") + std::string(g ? "GF" : "SF") + std::to_string(n + 1);
      out.push_back({k, exp.empty() ? "none" : exp, act.empty() ? "none" : act, want == got});
    } else {
      c.err(where, "unknown expectation '" + k + "'");
    }
  }
}

bool readFile(const std::string& p, std::string& out)
{
  std::ifstream f(p, std::ios::binary);
  if (!f) return false;
  std::stringstream ss;
  ss << f.rdbuf();
  out = ss.str();
  return true;
}

bool hasSuffix(const std::string& s, const char* suf)
{
  size_t n = strlen(suf);
  return s.size() >= n && lowerStr(s.substr(s.size() - n)) == suf;
}

bool isRadioFile(const std::string& path)
{
  auto s = path.find_last_of('/');
  return lowerStr(s == std::string::npos ? path : path.substr(s + 1)) == "radio.yml";
}

int countErrors(const FileResult& r)
{
  int n = 0;
  for (auto& f : r.findings)
    if (f.sev == Severity::Error) n++;
  return n;
}

}  // namespace

int simulateFiles(FILE* out, const std::vector<std::string>& files, const SimOptions& opt)
{
  std::string radioFile, modelFile;
  std::vector<std::string> scenarios;
  for (auto& f : files) {
    if (hasSuffix(f, ".json")) scenarios.push_back(f);
    else if (isRadioFile(f)) {
      if (!radioFile.empty()) { fprintf(stderr, "edgetx-lint: simulate takes at most one radio.yml\n"); return 2; }
      radioFile = f;
    } else {
      if (!modelFile.empty()) { fprintf(stderr, "edgetx-lint: simulate takes exactly one model file\n"); return 2; }
      modelFile = f;
    }
  }
  if (modelFile.empty() || scenarios.empty()) {
    fprintf(stderr, "edgetx-lint: simulate needs a model .yml and at least one scenario .json\n");
    return 2;
  }

  J doc = J::obj();
  doc.set("schema", 1);
  J tool = J::obj();
  tool.set("name", "edgetx-lint");
  tool.set("version", LINT_VERSION);
  tool.set("radio", LINT_RADIO);
  tool.set("edgetx", LINT_EDGETX_TAG);
  doc.set("tool", tool);
  doc.set("model", modelFile);
  doc.set("radio", radioFile.empty() ? J::null() : J::str(radioFile));
  J jsc = J::arr();
  std::string text;
  int failed = 0, loadErrors = 0;
  bool usageError = false;

  for (auto& sf : scenarios) {
    J scen;
    std::string src, perr;
    if (!readFile(sf, src)) { fprintf(stderr, "edgetx-lint: cannot read %s\n", sf.c_str()); return 2; }
    if (!jsonParse(src, scen, perr)) { fprintf(stderr, "edgetx-lint: %s: %s\n", sf.c_str(), perr.c_str()); return 2; }
    if (scen.t != J::Obj || !jget(scen, "steps") || jget(scen, "steps")->t != J::Arr) {
      fprintf(stderr, "edgetx-lint: %s: expected an object with a \"steps\" list\n", sf.c_str());
      return 2;
    }

    // fresh load per scenario: nothing carries over (sticky switch state,
    // timers, telemetry)
    Options lo;
    lo.format = "json";
    if (!radioFile.empty()) {
      lo.forceType = "radio";
      FileResult r = lintFile(radioFile, lo);
      if (!r.loadOk || countErrors(r)) loadErrors++;
    } else {
      generalDefault();
    }
    lo.forceType = "model";
    FileResult mr = lintFile(modelFile, lo);
    if (!mr.loadOk) {
      fprintf(stderr, "edgetx-lint: %s: EdgeTX could not load the model\n", modelFile.c_str());
      return 1;
    }
    if (countErrors(mr)) loadErrors++;

    S = Sim();
    // power-on defaults: switches up, sticks and pots centred, throttle at
    // idle (anaResetFiltered() alone would put every input at -100 %)
    anaResetFiltered();
    for (int i = 0; i < adcGetInputOffset(ADC_INPUT_FLEX) + adcGetMaxInputs(ADC_INPUT_FLEX); i++)
      anaSetFiltered(i, 0);
#if ETX_VERSION_NUM >= 21200
    const int allSwitches = switchGetMaxAllSwitches();
#else
    const int allSwitches = switchGetMaxSwitches() + switchGetMaxFctSwitches();
#endif
    for (int i = 0; i < allSwitches; i++) simuSetSwitch(i, -1);
    anaSetFiltered(inputMappingConvertMode(inputMappingGetThrottle()), (uint16_t)-RESX);

    Ctx c;
    c.file = sf;
    if (const J* st = jget(scen, "start")) {
      if (st->t != J::Obj) c.err("start", "must be an object");
      else applyState(*st, c, "start");
    }
    for (auto& kv : scen.kv)
      if (kv.first != "name" && kv.first != "start" && kv.first != "steps" && kv.first != "note")
        c.err("scenario", "unknown key '" + kv.first + "'");

    powerOn();

    std::string name = jget(scen, "name") && jget(scen, "name")->t == J::Str ? jget(scen, "name")->s : sf;
    J js = J::obj();
    js.set("file", sf);
    js.set("name", name);
    J jsteps = J::arr();
    int scenFailed = 0;
    text += name + " (" + sf + ")\n";

    const J& steps = *jget(scen, "steps");
    for (size_t si = 0; si < steps.a.size(); ++si) {
      const J& st = steps.a[si];
      std::string where = "step " + std::to_string(si + 1);
      if (st.t != J::Obj) { c.err(where, "must be an object"); continue; }
      std::string note = jget(st, "note") && jget(st, "note")->t == J::Str ? jget(st, "note")->s : "";
      applyState(st, c, where);
      double wait = 0.1;
      if (const J* w = jget(st, "wait")) {
        if (!num(w, wait) || wait < 0 || wait > 3600) { c.err(where, "wait must be seconds 0..3600"); wait = 0; }
      }
      tmrval_t before[TIMERS];
      for (int t = 0; t < TIMERS; ++t) before[t] = timersStates[t].val;
      S.firedSF.clear();
      S.firedGF.clear();
      long n = lround(wait * 100);
      if (si == 0 && n == 0) n = 1;  // at least the first mixer cycle
      for (long t = 0; t < n; ++t) tick();

      std::vector<Check> checks;
      if (const J* ex = jget(st, "expect")) checkExpect(*ex, c, where, checks, before);
      J jst = J::obj();
      jst.set("step", (long)si + 1);
      if (!note.empty()) jst.set("note", note);
      jst.set("time_s", J::real(S.ticks / 100.0));
      J jch = J::arr();
      bool stepOk = true;
      for (auto& ck : checks) {
        J x = J::obj();
        x.set("check", ck.what);
        x.set("expected", ck.expected);
        x.set("actual", ck.actual);
        x.set("ok", ck.ok);
        jch.push(x);
        if (!ck.ok) stepOk = false;
      }
      jst.set("checks", jch);
      jst.set("ok", stepOk);
      jsteps.push(jst);
      if (!stepOk) scenFailed++;
      if (!stepOk || opt.verbose) {
        char b[64];
        snprintf(b, sizeof(b), "  %s step %zu (t=%.2fs)", stepOk ? "ok  " : "FAIL", si + 1, S.ticks / 100.0);
        text += b;
        if (!note.empty()) text += ": " + note;
        text += "\n";
        for (auto& ck : checks)
          if (!ck.ok || opt.verbose)
            text += std::string("      ") + (ck.ok ? "  " : "✗ ") + ck.what + " = " + ck.actual +
                    " (expected " + ck.expected + ")\n";
      }
    }
    if (!c.errors.empty()) {
      for (auto& e : c.errors) fprintf(stderr, "edgetx-lint: %s: %s\n", sf.c_str(), e.c_str());
      usageError = true;
    }
    js.set("steps", jsteps);
    js.set("ok", scenFailed == 0);
    jsc.push(js);
    if (scenFailed) failed++;
    char b[96];
    snprintf(b, sizeof(b), "  %s: %zu step(s), %d failed\n", scenFailed ? "FAIL" : "PASS", steps.a.size(), scenFailed);
    text += b;
  }
  doc.set("scenarios", jsc);
  doc.set("lint_errors_in_inputs", loadErrors > 0);

  if (opt.format == "json") {
    std::string o;
    doc.dump(o, 0, true);
    o += '\n';
    fwrite(o.data(), 1, o.size(), out);
  } else {
    if (loadErrors)
      text += "note: an input has lint errors (run edgetx-lint check); results show what EdgeTX loads\n";
    text += std::to_string(scenarios.size()) + " scenario(s) on " + modelFile + " (" + LINT_RADIO +
            ", EdgeTX " + LINT_EDGETX_TAG + "): " + std::to_string(failed) + " failed\n";
    fwrite(text.data(), 1, text.size(), out);
  }
  if (usageError) return 2;
  return failed || loadErrors ? 1 : 0;
}
