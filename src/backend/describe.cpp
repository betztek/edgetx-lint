// edgetx-lint: `describe` - facts JSON about what the radio LOADS
//
// Every fact comes from the state EdgeTX's own loader leaves in g_model /
// g_eeGeneral (readModelYaml / loadRadioSettingsYaml, via lintFile()). Keys the
// radio ignores, lines after a parse abort, and values it clamps never reach
// that state, so they can't be documented by accident.
//
//  - "raw" tokens are produced by EdgeTX's own YAML writer callbacks for that
//    field (looked up in the compiled schema), i.e. exactly what the radio
//    writes back for the loaded value.
//  - "text" strings come from EdgeTX's UI helpers (getSourceString,
//    getSwitchPositionName, getCurveString, ...), so names match the radio
//    screen, with the radio font's icon glyphs mapped to Unicode or dropped.
//
// Struct layouts differ per EdgeTX version; differences are handled with
// ETX_VERSION_NUM / #ifdef only. Nothing in EdgeTX is modified.

#include "describe.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

#include "json.h"
#include "linter.h"
#include "report.h"

#include "etx.h"
#include "hal/adc_driver.h"
#include "switches.h"
#include "analogs.h"
#include "curves.h"
#if __has_include("telemetry/spektrum.h")
#include "telemetry/spektrum.h"  // spektrumSetDefault
#endif
#if defined(COLORLCD)
#if __has_include("mainview/widget.h")
#include "mainview/widget.h"  // 2.11+: WidgetFactory::getRegisteredWidgets()
#define ETX_REGISTERED_WIDGETS() WidgetFactory::getRegisteredWidgets()
#else
#include "widget.h"  // 2.10: free function
#define ETX_REGISTERED_WIDGETS() getRegisteredWidgets()
#endif
#endif

// simu drivers (targets/simu), as in simulate.cpp
void simuSetSwitch(uint8_t swtch, int8_t state);
extern void anaResetFiltered();
extern void anaSetFiltered(uint8_t chan, uint16_t val);

// ---------------------------------------------------------------- JSON

namespace {

// ---------------------------------------------------------------- text

// The radio font's icon glyphs (translations/untranslated.h CHAR_*) are
// encoded as "\302\2xx". Arrows become Unicode; type icons are dropped
// (the "kind" field says what a reference is).
std::string uiText(const char* s)
{
  std::string o;
  if (!s) return o;
  for (size_t i = 0; s[i]; ++i) {
    unsigned char c = (unsigned char)s[i];
    if (c == 0302 && s[i + 1]) {
      unsigned char g = (unsigned char)s[i + 1];
      if (g >= 0200 && g <= 0237) {
        ++i;
        switch (g) {
          case 0200: o += "→"; break;  // right
          case 0201: o += "←"; break;  // left
          case 0202: o += "↑"; break;  // up
          case 0203: o += "↓"; break;  // down
          case 0210: o += "Δ"; break;  // delta
          default: break;                   // type icon
        }
        continue;
      }
    }
    if (c >= 0x80 || c < 0x20) {
      // valid UTF-8 passes through; anything else is escaped
      int n = (c & 0xE0) == 0xC0 ? 1 : (c & 0xF0) == 0xE0 ? 2 : (c & 0xF8) == 0xF0 ? 3 : -1;
      bool ok = n > 0;
      for (int k = 1; ok && k <= n; ++k)
        ok = ((unsigned char)s[i + k] & 0xC0) == 0x80;
      if (ok) {
        o.append(s + i, n + 1);
        i += n;
        continue;
      }
      char b[8];
      snprintf(b, sizeof(b), "\\x%02X", c);
      o += b;
      continue;
    }
    o += (char)c;
  }
  // icons can leave a leading space in some builds
  while (!o.empty() && o[0] == ' ') o.erase(0, 1);
  return o;
}

std::string fixedStr(const char* p, size_t n)
{
  size_t l = strnlen(p, n);
  std::string s(p, l);
  while (!s.empty() && s.back() == ' ') s.pop_back();
  return uiText(s.c_str());
}
#define FSTR(a) fixedStr((a), sizeof(a))

// ---------------------------------------------------------------- schema access

const YamlNode* childArray(const YamlNode* container, const char* tag)
{
  for (const YamlNode* n = container->u._array.child; n && n->type != YDT_NONE; ++n)
    if (n->tag && !strcmp(n->tag, tag)) return n;
  return nullptr;
}

// Find attribute `tag` among `container`'s children; bit offset relative to
// the start of one element of `container`. Mirrors YamlTreeWalker::toNextAttr.
const YamlNode* findAttr(const YamlNode* container, const char* tag, uint32_t& ofs,
                         uint32_t base = 0)
{
  uint32_t o = base;
  for (const YamlNode* n = container->u._array.child; n && n->type != YDT_NONE; ++n) {
    if (n->type == YDT_UNION && (!n->tag || !n->tag[0])) {
      const YamlNode* r = findAttr(n, tag, ofs, o);
      if (r) return r;
    } else if (n->tag && !strcmp(n->tag, tag)) {
      ofs = o;
      return n;
    }
    if (container->type == YDT_UNION) continue;  // members overlap
    o += n->type == YDT_ARRAY ? (uint32_t)n->elmts * n->size : n->size;
  }
  return nullptr;
}

bool collect(void* opaque, const char* str, size_t len)
{
  ((std::string*)opaque)->append(str, len);
  return true;
}

std::string cleanToken(std::string s)
{
  while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
  if (s.size() >= 2 && s.front() == '"' && s.back() == '"') s = s.substr(1, s.size() - 2);
  return s;
}

// What EdgeTX's writer emits for attribute `tag` of the element at `elem`
// (a pointer to one struct described by `container`).
std::string tok(const YamlNode* container, const char* tag, const void* elem)
{
  if (!container) return "";
  uint32_t ofs = 0;
  const YamlNode* n = findAttr(container, tag, ofs);
  if (!n) return "";
  uint8_t* p = (uint8_t*)elem + (ofs >> 3);
  uint32_t bo = ofs & 7;
  std::string s;
  switch (n->type) {
    case YDT_CUSTOM:
      if (n->u._cust_attr.write) {
        YamlTreeWalker w;  // not used by the writers we call; passed for safety
        n->u._cust_attr.write(&w, p, bo, collect, &s);
      }
      break;
    case YDT_SIGNED:
    case YDT_UNSIGNED: {
      uint32_t i = yaml_get_bits(p, bo, n->size);
      if (n->u._cust.uint_to_cust)
        n->u._cust.uint_to_cust(n, i, collect, &s);
      else if (n->type == YDT_SIGNED)
        s = std::to_string(yaml_to_signed(i, n->size));
      else
        s = std::to_string(i);
      break;
    }
    case YDT_ENUM: {
      uint32_t i = yaml_get_bits(p, bo, n->size);
      const char* e = yaml_output_enum(i, n->u._enum.choices);
      if (!e) e = yaml_output_enum(yaml_to_signed(i, n->size), n->u._enum.choices);
      s = e ? e : std::to_string(i);
      break;
    }
    case YDT_STRING:
      s = fixedStr((const char*)p, n->size >> 3);
      break;
    default:
      break;
  }
  return cleanToken(s);
}

struct Schema {
  const YamlNode* model = nullptr;
  const YamlNode* mix = nullptr;
  const YamlNode* expo = nullptr;
  const YamlNode* limit = nullptr;
  const YamlNode* timer = nullptr;
  const YamlNode* fm = nullptr;
  const YamlNode* ls = nullptr;
  const YamlNode* cfn = nullptr;
  const YamlNode* module = nullptr;
  const YamlNode* trainer = nullptr;
  const YamlNode* gvar = nullptr;
  const YamlNode* swash = nullptr;
  const YamlNode* rfAlarms = nullptr;

  // a struct member of an element node (e.g. mixData -> curve)
  static const YamlNode* sub(const YamlNode* c, const char* tag)
  {
    uint32_t o;
    return c ? findAttr(c, tag, o) : nullptr;
  }

  void init()
  {
    model = get_modeldata_nodes();
    mix = childArray(model, "mixData");
    expo = childArray(model, "expoData");
    limit = childArray(model, "limitData");
    timer = childArray(model, "timers");
    fm = childArray(model, "flightModeData");
    ls = childArray(model, "logicalSw");
    cfn = childArray(model, "customFn");
    module = childArray(model, "moduleData");
    trainer = childArray(model, "trainerData");
    gvar = childArray(model, "gvars");
    swash = childArray(model, "swashR");
    rfAlarms = childArray(model, "rfAlarms");
  }
};

Schema S;

// ---------------------------------------------------------------- references

J switchRef(swsrc_t sw, const std::string& raw)
{
  J j = J::obj();
  j.set("raw", raw);
  if (sw == SWSRC_NONE) {
    j.set("kind", "none");
    j.set("text", "");
    return j;
  }
  j.set("text", uiText(getSwitchPositionName(sw)));
  bool neg = sw < 0;
  swsrc_t a = neg ? -sw : sw;
  if (neg) j.set("negated", true);
  if (a >= SWSRC_FIRST_SWITCH && a <= SWSRC_LAST_SWITCH) {
    div_t si = switchInfo(a);
    char name[32] = {0};
    getSwitchName(name, si.quot);
    static const char* pos[] = {"up", "middle", "down"};
    j.set("kind", "switch");
    j.set("switch", uiText(name));
    j.set("position", si.rem >= 0 && si.rem <= 2 ? pos[si.rem] : "?");
  } else if (a >= SWSRC_FIRST_MULTIPOS_SWITCH && a <= SWSRC_LAST_MULTIPOS_SWITCH) {
    j.set("kind", "multipos");
    j.set("position", (long)((a - SWSRC_FIRST_MULTIPOS_SWITCH) % XPOTS_MULTIPOS_COUNT + 1));
  } else if (a >= SWSRC_FIRST_TRIM && a <= SWSRC_LAST_TRIM) {
    j.set("kind", "trim");
  } else if (a >= SWSRC_FIRST_LOGICAL_SWITCH && a <= SWSRC_LAST_LOGICAL_SWITCH) {
    j.set("kind", "logical");
    j.set("index", (long)(a - SWSRC_FIRST_LOGICAL_SWITCH + 1));
  } else if (a == SWSRC_ON) {
    j.set("kind", "on");
  } else if (a == SWSRC_ONE) {
    j.set("kind", "one");
  } else if (a >= SWSRC_FIRST_FLIGHT_MODE && a <= SWSRC_LAST_FLIGHT_MODE) {
    j.set("kind", "flight_mode");
    j.set("index", (long)(a - SWSRC_FIRST_FLIGHT_MODE));
  } else if (a >= SWSRC_FIRST_SENSOR && a <= SWSRC_LAST_SENSOR) {
    j.set("kind", "telemetry");
  } else {
    j.set("kind", "other");
  }
  return j;
}

const char* sourceKind(mixsrc_t a)
{
  if (a == MIXSRC_NONE) return "none";
  if (a >= MIXSRC_FIRST_INPUT && a <= MIXSRC_LAST_INPUT) return "input";
#if defined(LUA_INPUTS)
  if (a >= MIXSRC_FIRST_LUA && a <= MIXSRC_LAST_LUA) return "lua";
#endif
  if (a >= MIXSRC_FIRST_STICK && a <= MIXSRC_LAST_STICK) return "stick";
  if (a >= MIXSRC_FIRST_POT && a <= MIXSRC_LAST_POT) return "pot";
  if (a == MIXSRC_MIN || a == MIXSRC_MAX) return "constant";
  if (a >= MIXSRC_FIRST_HELI && a <= MIXSRC_LAST_HELI) return "heli";
  if (a >= MIXSRC_FIRST_TRIM && a <= MIXSRC_LAST_TRIM) return "trim";
  if (a >= MIXSRC_FIRST_SWITCH && a <= MIXSRC_LAST_SWITCH) return "switch";
  if (a >= MIXSRC_FIRST_LOGICAL_SWITCH && a <= MIXSRC_LAST_LOGICAL_SWITCH) return "logical";
  if (a >= MIXSRC_FIRST_TRAINER && a <= MIXSRC_LAST_TRAINER) return "trainer";
  if (a >= MIXSRC_FIRST_CH && a <= MIXSRC_LAST_CH) return "channel";
  if (a >= MIXSRC_FIRST_GVAR && a <= MIXSRC_LAST_GVAR) return "gvar";
  if (a >= MIXSRC_FIRST_TIMER && a <= MIXSRC_LAST_TIMER) return "timer";
  if (a >= MIXSRC_TX_VOLTAGE && a < MIXSRC_FIRST_TIMER) return "radio";  // TX battery, time, GPS...
  if (a >= MIXSRC_FIRST_TELEM) return "telemetry";
  return "other";
}

J sourceRef(mixsrc_t src, const std::string& raw)
{
  J j = J::obj();
  j.set("raw", raw);
  mixsrc_t a = src < 0 ? -src : src;
  j.set("kind", sourceKind(a));
  if (src < 0) j.set("negated", true);
  j.set("text", src == MIXSRC_NONE ? std::string() : uiText(getSourceString(src)));
  if (a >= MIXSRC_FIRST_INPUT && a <= MIXSRC_LAST_INPUT)
    j.set("index", (long)(a - MIXSRC_FIRST_INPUT + 1));
  else if (a >= MIXSRC_FIRST_CH && a <= MIXSRC_LAST_CH)
    j.set("index", (long)(a - MIXSRC_FIRST_CH + 1));
  else if (a >= MIXSRC_FIRST_GVAR && a <= MIXSRC_LAST_GVAR)
    j.set("index", (long)(a - MIXSRC_FIRST_GVAR + 1));
  else if (a >= MIXSRC_FIRST_LOGICAL_SWITCH && a <= MIXSRC_LAST_LOGICAL_SWITCH)
    j.set("index", (long)(a - MIXSRC_FIRST_LOGICAL_SWITCH + 1));
  else if (a >= MIXSRC_FIRST_TELEM && a <= MIXSRC_LAST_TELEM) {
    // sources point at sensors by POSITION (tele(n)): deleting and
    // rediscovering sensors renumbers them, so say which sensor this is now
    int k = (a - MIXSRC_FIRST_TELEM) / 3;
    static const char* fields[] = {"value", "min", "max"};
    J sn = J::obj();
    sn.set("index", (long)k + 1);
    std::string l = FSTR(g_model.telemetrySensors[k].label);
    sn.set("label", l);
    sn.set("exists", !l.empty());
    sn.set("field", fields[(a - MIXSRC_FIRST_TELEM) % 3]);
    j.set("sensor", sn);
  }
  return j;
}

std::string gvarName(int idx0)
{
  if (idx0 < 0 || idx0 >= MAX_GVARS) return "";
  return FSTR(g_model.gvars[idx0].name);
}

// A numeric field that may instead hold a global variable (<= 2.10, encoded
// in the number range and written as "GVn"/"-GVn") or any source (>= 2.11,
// SourceNumVal). `unit` is appended to literal values in "text".
J valueRef(const YamlNode* container, const char* tag, const void* elem, const char* unit,
           long add = 0, double scale = 1.0)
{
  std::string raw = tok(container, tag, elem);
  J j = J::obj();
  j.set("raw", raw);
  static const std::regex num(R"(-?[0-9]+)");
  static const std::regex gv(R"((-?)GV([0-9]+))");
  std::smatch m;
  if (std::regex_match(raw, num)) {
    double v = add + strtol(raw.c_str(), nullptr, 10) * scale;
    j.set("value", J::real(v));
    char b[48];
    snprintf(b, sizeof(b), "%.6g%s", v, unit);
    j.set("text", b);
    return j;
  }
#if ETX_VERSION_NUM >= 21100
  {
    uint32_t ofs = 0;
    const YamlNode* n = findAttr(container, tag, ofs);
    if (n && n->size == 11) {
      SourceNumVal v;
      v.rawValue = yaml_get_bits((uint8_t*)elem + (ofs >> 3), ofs & 7, n->size);
      if (v.isSource) {
        mixsrc_t src = v.value;
        J s = sourceRef(src, raw);
        mixsrc_t a = src < 0 ? -src : src;
        if (a >= MIXSRC_FIRST_GVAR && a <= MIXSRC_LAST_GVAR) {
          int i = a - MIXSRC_FIRST_GVAR;
          j.set("gvar", (long)(i + 1));
          if (src < 0) j.set("negated", true);
          std::string nm = gvarName(i);
          j.set("text", std::string(src < 0 ? "-" : "") + "GV" + std::to_string(i + 1) +
                            (nm.empty() ? "" : " (" + nm + ")"));
        } else {
          j.set("text", s.kv.size() ? uiText(getSourceString(src)) : raw);
        }
        j.set("source", s);
        return j;
      }
    }
  }
#endif
  if (std::regex_match(raw, m, gv)) {
    int i = atoi(m[2].str().c_str()) - 1;
    bool neg = !m[1].str().empty();
    j.set("gvar", (long)(i + 1));
    if (neg) j.set("negated", true);
    std::string nm = gvarName(i);
    j.set("text", std::string(neg ? "-" : "") + "GV" + std::to_string(i + 1) +
                      (nm.empty() ? "" : " (" + nm + ")"));
    return j;
  }
  j.set("text", raw);
  return j;
}

// flightModes bitmask: bit i set = disabled in flight mode i
J fmMask(uint32_t mask)
{
  J j = J::obj();
  J on = J::arr();
  std::string txt;
  int n = 0;
  for (int i = 0; i < MAX_FLIGHT_MODES; ++i)
    if (!(mask & (1u << i))) {
      on.push(J::num(i));
      txt += std::string(n++ ? ",FM" : "FM") + std::to_string(i);
    }
  j.set("mask", (long)mask);
  j.set("active_in", on);
  j.set("text", mask == 0 ? std::string("all") : n == 0 ? std::string("none") : txt);
  return j;
}

J curveRef(const YamlNode* container, const void* curveElem, const CurveRef& c)
{
  const YamlNode* cn = Schema::sub(container, "curve");
  J j = J::obj();
  static const char* names[] = {"diff", "expo", "func", "custom"};
  j.set("type", c.type < 4 ? names[c.type] : "unknown");
  if (c.type == CURVE_REF_DIFF || c.type == CURVE_REF_EXPO) {
    J v = valueRef(cn, "value", curveElem, "%");
    std::string raw, vt;
    for (auto& p : v.kv) {
      if (p.first == "raw") raw = p.second.s;
      if (p.first == "text") vt = p.second.s;
    }
    j.set("value", v);
    j.set("text", raw == "0" ? std::string() : std::string(c.type ? "Expo " : "Diff ") + vt);
  } else if (c.type == CURVE_REF_FUNC) {
    j.set("value", (long)c.value);
    char b[32] = {0};
    getStringAtIndex(b, STR_VCURVEFUNC, c.value);
    j.set("text", uiText(b));
  } else if (c.type == CURVE_REF_CUSTOM) {
    j.set("value", (long)c.value);
    j.set("text", uiText(getCurveString(c.value)));
  }
  return j;
}

// ---------------------------------------------------------------- multi

struct MultiProto {
  std::string name;
  std::vector<std::string> subs;
};

std::map<int, MultiProto> loadMulti(const std::string& path)
{
  std::map<int, MultiProto> t;
  std::ifstream f(path);
  std::string line;
  while (std::getline(f, line)) {
    while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
    std::vector<std::string> parts;
    std::stringstream ss(line);
    std::string p;
    while (std::getline(ss, p, ',')) parts.push_back(p);
    if (parts.size() < 2 || parts[0].empty()) continue;
    if (!std::all_of(parts[0].begin(), parts[0].end(), ::isdigit)) continue;
    MultiProto m;
    m.name = parts[1];
    m.subs.assign(parts.begin() + 2, parts.end());
    t[atoi(parts[0].c_str())] = m;
  }
  return t;
}

// ---------------------------------------------------------------- sections

J lintJson(const FileResult& r)
{
  J j = J::obj();
  int e = 0, w = 0, i = 0;
  J fs = J::arr();
  for (auto& f : r.findings) {
    if (f.sev == Severity::Error) e++;
    else if (f.sev == Severity::Warning) w++;
    else i++;
    J x = J::obj();
    x.set("severity", severityName(f.sev));
    x.set("rule", f.rule);
    x.set("line", f.line);
    x.set("path", f.path);
    x.set("message", f.message);
    if (!f.hint.empty()) x.set("hint", f.hint);
    fs.push(x);
  }
  j.set("errors", e);
  j.set("warnings", w);
  j.set("infos", i);
  j.set("findings", fs);
  return j;
}

J modules(const std::map<int, MultiProto>& multi, bool haveMulti)
{
  J arr = J::arr();
  for (int i = 0; i < NUM_MODULES; ++i) {
    const ModuleData& md = g_model.moduleData[i];
    J m = J::obj();
    m.set("index", i);
    m.set("slot", i == 0 ? "internal" : i == 1 ? "external" : "other");
    std::string type = tok(S.module, "type", &md);
    m.set("type", type);
    if (md.type == MODULE_TYPE_NONE) {
      m.set("enabled", false);
      arr.push(m);
      continue;
    }
    m.set("enabled", true);
    std::string sub = tok(S.module, "subType", &md);
    J proto = J::obj();
    proto.set("raw", sub);
    std::string text;
    if (md.type == MODULE_TYPE_MULTIMODULE) {
      int p = -1, s = -1;
      if (sscanf(sub.c_str(), "%d,%d", &p, &s) == 2) {
        proto.set("protocol", (long)p);
        proto.set("subtype", (long)s);
        auto it = multi.find(p);
        if (it != multi.end()) {
          text = it->second.name;
          if (!it->second.subs.empty())
            text += " / " + (s >= 0 && s < (int)it->second.subs.size() ? it->second.subs[s]
                                                                        : "subtype " + std::to_string(s));
        } else if (haveMulti) {
          text = "unknown protocol " + std::to_string(p);
        }
      }
    } else if (md.type == MODULE_TYPE_CROSSFIRE) {
      text = "CRSF";
    }
    proto.set("text", text);
    m.set("protocol", proto);
    std::string cs = tok(S.module, "channelsStart", &md);
    std::string cc = tok(S.module, "channelsCount", &md);
    J ch = J::obj();
    long start = atol(cs.c_str()) + 1;
    long count = atol(cc.c_str());
    ch.set("start", start);
    ch.set("count", count);
    ch.set("text", "CH" + std::to_string(start) + "-CH" + std::to_string(start + count - 1));
    m.set("channels", ch);
    m.set("failsafe", tok(S.module, "failsafeMode", &md));
    arr.push(m);
  }
  return arr;
}

J timers()
{
  J arr = J::arr();
  for (int i = 0; i < MAX_TIMERS; ++i) {
    const TimerData& t = g_model.timers[i];
    if (t.mode == TMRMODE_OFF) continue;
    J j = J::obj();
    j.set("index", i + 1);
    j.set("name", FSTR(t.name));
    j.set("mode", tok(S.timer, "mode", &t));
    j.set("switch", switchRef(t.swtch, tok(S.timer, "swtch", &t)));
    j.set("start_s", (long)t.start);
    j.set("countdown_beep", tok(S.timer, "countdownBeep", &t));
    j.set("minute_beep", (bool)t.minuteBeep);
    j.set("persistent", tok(S.timer, "persistent", &t));
    arr.push(j);
  }
  return arr;
}

// ---------------------------------------------------------------- trims
//
// What each trim does, measured on EdgeTX's own mixer. For every state of
// the switches that gate input lines, mix lines and flight modes, each trim
// is moved the way checkTrims() moves it (setTrimValue() on the active flight
// mode, clamped to the trim range) and the channel outputs are compared, the
// way EdgeTX's own moveTrimsToOffsets() compares them: evalFlightModeMixes()
// then applyLimits(). The mixer runs in its steady-state mode
// (e_perout_mode_inactive_flight_mode, as for fading flight modes): no mix
// delays, slow-downs settle at once. Special functions (channel overrides,
// trainer) are not run.
//
// States: every position of each physical switch that gates an input line, a
// mix line or a flight mode; each logical switch used there is on or off
// (substituted by ON / !ON in a scratch copy of those lines: logical switches
// are not evaluated, so their own conditions are not taken into account).
// Sticks centred, throttle at idle, pots centred, other switches up.

const int kTrimMove = 64;          // trim units per test move (normal range +-128)
const long kMaxTrimStates = 4096;  // more combinations: reference state only

struct TrimVar {
  bool ls = false;        // logical switch (substituted) or physical switch
  int idx = 0;            // switch index or LS index (0-based)
  std::vector<int> vals;  // physical: -1 up, 0 mid, 1 down; LS: 0 off, 1 on
  std::string name;
};

swsrc_t trimVarSwitch(const TrimVar& v, int val)
{
  if (v.ls) {
    swsrc_t s = SWSRC_FIRST_LOGICAL_SWITCH + v.idx;
    return val ? s : -s;
  }
  return SWSRC_FIRST_SWITCH + v.idx * 3 + (val + 1);
}

std::string swtchTok(swsrc_t sw)
{
  MixData tmp;
  memset((void*)&tmp, 0, sizeof(tmp));
  tmp.swtch = sw;
  return tok(S.mix, "swtch", &tmp);
}

int switchTypeOf(int idx)
{
#if defined(SWITCH_CONFIG)
  return SWITCH_CONFIG(idx);
#else
  return g_model.getSwitchType(idx);
#endif
}

void addTrimVar(std::vector<TrimVar>& vars, swsrc_t sw)
{
  int a = sw < 0 ? -sw : sw;
  TrimVar v;
  if (a >= SWSRC_FIRST_SWITCH && a <= SWSRC_LAST_SWITCH) {
    v.idx = (a - SWSRC_FIRST_SWITCH) / 3;
    if (v.idx >= switchGetMaxSwitches()) return;  // function switches: as they are
    int type = switchTypeOf(v.idx);
    if (type == SWITCH_NONE) return;
    v.vals = type == SWITCH_3POS ? std::vector<int>{-1, 0, 1} : std::vector<int>{-1, 1};
    char name[32] = {0};
    getSwitchName(name, v.idx);
    v.name = uiText(name);
  } else if (a >= SWSRC_FIRST_LOGICAL_SWITCH && a <= SWSRC_LAST_LOGICAL_SWITCH) {
    v.ls = true;
    v.idx = a - SWSRC_FIRST_LOGICAL_SWITCH;
    v.vals = {0, 1};
    v.name = "L" + std::to_string(v.idx + 1);
  } else {
    return;  // ON, trims, telemetry, flight modes...: as they are
  }
  for (auto& o : vars)
    if (o.ls == v.ls && o.idx == v.idx) return;
  vars.push_back(v);
}

// LS reference -> ON / !ON for the state being measured
template <class T>
void substituteLs(T& field, const std::vector<TrimVar>& vars, const std::vector<int>& digit)
{
  swsrc_t s = field;
  int a = s < 0 ? -s : s;
  if (a < SWSRC_FIRST_LOGICAL_SWITCH || a > SWSRC_LAST_LOGICAL_SWITCH) return;
  for (size_t k = 0; k < vars.size(); ++k) {
    if (!vars[k].ls || vars[k].idx != a - SWSRC_FIRST_LOGICAL_SWITCH) continue;
    swsrc_t on = vars[k].vals[digit[k]] ? SWSRC_ON : -SWSRC_ON;
    field = s < 0 ? -on : on;
    return;
  }
}

void trimEval(int16_t* out)
{
  evalFlightModeMixes(e_perout_mode_inactive_flight_mode, 0);
  for (int i = 0; i < MAX_OUTPUT_CHANNELS; ++i) out[i] = applyLimits(i, chans[i]);
}

const char* trimModeName(const trim_t& t, int fm, int& fromFm)
{
  fromFm = -1;
  if (t.mode == TRIM_MODE_NONE) return "off";
  if (t.mode == TRIM_MODE_3POS) return "3pos";
  int p = t.mode >> 1;
  if (fm == 0 || p == fm) return "own";  // getTrimValue(): FM0 always uses its own
  fromFm = p;
  return (t.mode & 1) ? "add" : "fm";
}

J fmTrims(int fm)
{
  J arr = J::arr();
  for (int t = 0; t < keysGetMaxTrims(); ++t) {
    const trim_t& tr = g_model.flightModeData[fm].trim[t];
    int from;
    J j = J::obj();
    j.set("trim", t + 1);
    j.set("mode", trimModeName(tr, fm, from));
    if (from >= 0) j.set("from_fm", from);
    j.set("value", (long)tr.value);
    arr.push(j);
  }
  return arr;
}

J inputTrim(const ExpoData& e)
{
  J j = J::obj();
  j.set("raw", tok(S.expo, "trimSource", &e));
  int ts = e.trimSource;
  int src = (int)e.srcRaw;
  if (src < 0) src = -src;
  int eff = -1;
  if (ts < TRIM_ON) {
    j.set("kind", "trim");
    eff = -ts - 1;
  } else if (ts == TRIM_ON) {
    j.set("kind", "own");  // the stick's own trim; none for other sources
    if (src >= MIXSRC_FIRST_STICK && src <= MIXSRC_LAST_STICK) eff = src - MIXSRC_FIRST_STICK;
  } else {
    j.set("kind", "off");
  }
  j.set("trim", eff >= 0 ? J::num(eff + 1) : J::null());
  j.set("text", eff >= 0 ? uiText(getSourceString(MIXSRC_FIRST_TRIM + eff)) : std::string());
  return j;
}

J trimSettings()
{
  J j = J::obj();
  J st = J::obj();
  int inc = g_model.trimInc;  // -2 exponential, -1..2: 1, 2, 4, 8 units (checkTrims)
  static const char* names[] = {"exponential", "extra_fine", "fine", "medium", "coarse"};
  st.set("raw", tok(S.model, "trimInc", &g_model));
  st.set("name", inc >= -2 && inc <= 2 ? names[inc + 2] : "?");
  st.set("units", inc == -2 ? J::null() : J::num(1L << (inc + 1)));
  j.set("step", st);
  j.set("extended", (bool)g_model.extendedTrims);
  j.set("range", (long)(g_model.extendedTrims ? TRIM_EXTENDED_MAX : TRIM_MAX));
  J th = J::obj();
  int thr = g_model.getThrottleStickTrimSource() - MIXSRC_FIRST_TRIM;
  th.set("trim", thr + 1);
  th.set("text", uiText(getSourceString(MIXSRC_FIRST_TRIM + thr)));
  th.set("idle_only", (bool)g_model.thrTrim);
  th.set("throttle_reversed", (bool)g_model.throttleReversed);
  j.set("throttle_trim", th);
  return j;
}

double outPct(int d) { return std::round(d * 1000.0 / RESX) / 10.0; }

void trimFacts(J& m)
{
  const int nTrims = keysGetMaxTrims();
  static decltype(g_model.mixData) mixSave;
  static decltype(g_model.expoData) expoSave;
  static decltype(g_model.flightModeData) fmSave, fmMove;
  memcpy((void*)mixSave, g_model.mixData, sizeof(mixSave));
  memcpy((void*)expoSave, g_model.expoData, sizeof(expoSave));
  memcpy((void*)fmSave, g_model.flightModeData, sizeof(fmSave));

  // what gates the lines a trim can reach
  std::vector<TrimVar> vars;
  for (int i = 0; i < MAX_EXPOS && EXPO_VALID(&g_model.expoData[i]); ++i)
    addTrimVar(vars, g_model.expoData[i].swtch);
  for (int i = 0; i < MAX_MIXERS && g_model.mixData[i].srcRaw; ++i)
    addTrimVar(vars, g_model.mixData[i].swtch);
  for (int i = 1; i < MAX_FLIGHT_MODES; ++i) addTrimVar(vars, g_model.flightModeData[i].swtch);
  std::stable_sort(vars.begin(), vars.end(), [](const TrimVar& a, const TrimVar& b) {
    return a.ls != b.ls ? !a.ls : a.idx < b.idx;
  });
  long combos = 1;
  for (auto& v : vars) combos *= (long)v.vals.size();
  bool limited = combos > kMaxTrimStates;
  J test = J::obj();
  test.set("move_units", (long)kTrimMove);
  J vn = J::arr();
  for (auto& v : vars) vn.push(J::str(v.name));
  test.set("variables", vn);
  test.set("combinations", limited ? 1L : combos);
  test.set("limited", limited);
  if (limited) {  // reference state only: switches up, logical switches off
    for (auto& v : vars) v.vals.resize(1);
    combos = 1;
  }

  // mixer state as at power-on, without the time-dependent parts
  memset(chans, 0, sizeof(chans));
  memset(ex_chans, 0, sizeof(ex_chans));
  memset(act, 0, sizeof(act));
  memset((void*)mixState, 0, sizeof(mixState));
  customFunctionsReset();
#if defined(OVERRIDE_CHANNEL_FUNCTION)
  // as evalMixes() does without active functions: no channel override
  for (int i = 0; i < MAX_OUTPUT_CHANNELS; i++) safetyCh[i] = OVERRIDE_CHANNEL_UNDEFINED;
#endif
  logicalSwitchesReset();
  loadCurves();
  trimsCheckTimer = 0;
  s_mixer_first_run_done = false;  // slow-downs settle at once
  anaResetFiltered();
  for (int i = 0; i < adcGetInputOffset(ADC_INPUT_FLEX) + adcGetMaxInputs(ADC_INPUT_FLEX); i++)
    anaSetFiltered(i, 0);
  anaSetFiltered(inputMappingConvertMode(inputMappingGetThrottle()), (uint16_t)-RESX);

  struct ChRes {
    int moved = 0;
    int up = 0, down = 0;  // largest change (output units) for a trim move up / down
    std::vector<char> at;  // moved in combination c
  };
  struct Res {
    int n = 0;  // combinations selecting this FM
    bool adjustable = true;
    std::map<int, ChRes> ch;
  };
  std::vector<std::vector<Res>> res(MAX_FLIGHT_MODES, std::vector<Res>(nTrims));
  std::vector<int> fmOf(combos);
  std::vector<std::vector<int>> digits(combos, std::vector<int>(vars.size()));

#if ETX_VERSION_NUM >= 21200
  const int allSwitches = switchGetMaxAllSwitches();
#else
  const int allSwitches = switchGetMaxSwitches() + switchGetMaxFctSwitches();
#endif
  int16_t base[MAX_OUTPUT_CHANNELS], moved[MAX_OUTPUT_CHANNELS];
  for (long c = 0; c < combos; ++c) {
    long r = c;
    for (size_t k = 0; k < vars.size(); ++k) {
      digits[c][k] = (int)(r % (long)vars[k].vals.size());
      r /= (long)vars[k].vals.size();
    }
    memcpy((void*)g_model.mixData, mixSave, sizeof(mixSave));
    memcpy((void*)g_model.expoData, expoSave, sizeof(expoSave));
    memcpy((void*)g_model.flightModeData, fmSave, sizeof(fmSave));
    for (int i = 0; i < MAX_EXPOS && EXPO_VALID(&g_model.expoData[i]); ++i) {
      swsrc_t s = g_model.expoData[i].swtch;
      substituteLs(s, vars, digits[c]);
      g_model.expoData[i].swtch = s;
    }
    for (int i = 0; i < MAX_MIXERS && g_model.mixData[i].srcRaw; ++i) {
      swsrc_t s = g_model.mixData[i].swtch;
      substituteLs(s, vars, digits[c]);
      g_model.mixData[i].swtch = s;
    }
    for (int i = 1; i < MAX_FLIGHT_MODES; ++i) {
      swsrc_t s = g_model.flightModeData[i].swtch;
      substituteLs(s, vars, digits[c]);
      g_model.flightModeData[i].swtch = s;
    }
    for (int i = 0; i < allSwitches; i++) simuSetSwitch(i, -1);
    for (size_t k = 0; k < vars.size(); ++k)
      if (!vars[k].ls) simuSetSwitch(vars[k].idx, vars[k].vals[digits[c][k]]);
    getSwitchesPosition(true);

    int fm = getFlightMode();
    mixerCurrentFlightMode = fm;
    fmOf[c] = fm;
    trimEval(base);
    const int tMax = g_model.extendedTrims ? TRIM_EXTENDED_MAX : TRIM_MAX;
    const int tMin = g_model.extendedTrims ? TRIM_EXTENDED_MIN : TRIM_MIN;
    for (int t = 0; t < nTrims; ++t) {
      Res& rs = res[fm][t];
      rs.n++;
      for (int dir = 1; dir >= -1; dir -= 2) {
        memcpy((void*)fmMove, g_model.flightModeData, sizeof(fmMove));
        int before = getTrimValue(fm, t);
        int after = limit<int>(tMin, before + dir * kTrimMove, tMax);
        bool ok = setTrimValue(fm, t, after);
        if (ok) trimEval(moved);
        memcpy((void*)g_model.flightModeData, fmMove, sizeof(fmMove));
        if (!ok) {  // trim disabled or a 3-position switch in this FM
          rs.adjustable = false;
          break;
        }
        for (int i = 0; i < MAX_OUTPUT_CHANNELS; ++i) {
          int d = moved[i] - base[i];
          if (!d) continue;
          ChRes& cr = rs.ch[i];
          if (cr.at.empty()) cr.at.assign(combos, 0);
          if (!cr.at[c]) cr.moved++;
          cr.at[c] = 1;
          int& best = dir > 0 ? cr.up : cr.down;
          if (abs(d) > abs(best)) best = d;
        }
      }
    }
  }
  memcpy((void*)g_model.mixData, mixSave, sizeof(mixSave));
  memcpy((void*)g_model.expoData, expoSave, sizeof(expoSave));
  memcpy((void*)g_model.flightModeData, fmSave, sizeof(fmSave));
  for (int i = 0; i < allSwitches; i++) simuSetSwitch(i, -1);
  getSwitchesPosition(true);
  mixerCurrentFlightMode = 0;

  // stride of each variable in the combination index
  std::vector<long> stride(vars.size());
  for (size_t k = 0, s = 1; k < vars.size(); ++k) {
    stride[k] = (long)s;
    s *= vars[k].vals.size();
  }

  const int thr = g_model.getThrottleStickTrimSource() - MIXSRC_FIRST_TRIM;
  J arr = J::arr();
  for (int t = 0; t < nTrims; ++t) {
    J j = J::obj();
    j.set("index", t + 1);
    {
      MixData tmp;
      memset((void*)&tmp, 0, sizeof(tmp));
      tmp.srcRaw = MIXSRC_FIRST_TRIM + t;
      j.set("source", sourceRef(MIXSRC_FIRST_TRIM + t, tok(S.mix, "srcRaw", &tmp)));
    }
    j.set("stick", t < 4 ? J::str(uiText(getMainControlLabel(t))) : J::null());
    j.set("throttle", t == thr);
    bool acts = false;
    J fms = J::arr();
    for (int fm = 0; fm < MAX_FLIGHT_MODES; ++fm) {
      if (fm > 0 && fmSave[fm].swtch == SWSRC_NONE) continue;  // never active
      const Res& rs = res[fm][t];
      int from;
      J f = J::obj();
      f.set("fm", fm);
      f.set("mode", trimModeName(fmSave[fm].trim[t], fm, from));
      if (from >= 0) f.set("from_fm", from);
      f.set("value", (long)fmSave[fm].trim[t].value);
      f.set("reachable", rs.n > 0);
      f.set("adjustable", rs.adjustable);
      J chs = J::arr();
      for (auto& kv : rs.ch) {
        const ChRes& cr = kv.second;
        J c = J::obj();
        c.set("channel", kv.first + 1);
        c.set("name", FSTR(g_model.limitData[kv.first].name));
        c.set("up_pct", J::real(outPct(cr.up)));
        c.set("down_pct", J::real(outPct(cr.down)));
        bool cond = cr.moved < rs.n;
        c.set("conditional", cond);
        J dep = J::arr();
        std::vector<size_t> depIdx;
        if (cond) {
          for (size_t k = 0; k < vars.size(); ++k) {
            bool matters = false;
            for (long x = 0; x < combos && !matters; ++x) {
              if (fmOf[x] != fm) continue;
              for (size_t v = 0; v < vars[k].vals.size() && !matters; ++v) {
                long y = x + ((long)v - digits[x][k]) * stride[k];
                if (y != x && fmOf[y] == fm && cr.at[y] != cr.at[x]) matters = true;
              }
            }
            if (matters) {
              dep.push(J::str(vars[k].name));
              depIdx.push_back(k);
            }
          }
        }
        c.set("depends_on", dep);
        J when = J::arr();
        if (depIdx.size() == 1) {
          size_t k = depIdx[0];
          for (size_t v = 0; v < vars[k].vals.size(); ++v) {
            bool any = false;
            for (long x = 0; x < combos && !any; ++x)
              any = fmOf[x] == fm && digits[x][k] == (int)v && cr.at[x];
            if (!any) continue;
            swsrc_t sw = trimVarSwitch(vars[k], vars[k].vals[v]);
            when.push(switchRef(sw, swtchTok(sw)));
          }
        }
        c.set("when", when);
        chs.push(c);
        acts = true;
      }
      f.set("channels", chs);
      fms.push(f);
    }
    j.set("flight_modes", fms);
    j.set("acts", acts);
    arr.push(j);
  }
  m.set("trim_settings", trimSettings());
  m.set("trim_test", test);
  m.set("trims", arr);
}

J flightModes()
{
  J arr = J::arr();
  for (int i = 0; i < MAX_FLIGHT_MODES; ++i) {
    const FlightModeData& f = g_model.flightModeData[i];
    std::string name = FSTR(f.name);
    if (i > 0 && f.swtch == SWSRC_NONE && name.empty()) continue;
    J j = J::obj();
    j.set("index", i);
    j.set("name", name);
    j.set("switch", switchRef(i == 0 ? SWSRC_NONE : f.swtch, i == 0 ? "" : tok(S.fm, "swtch", &f)));
    j.set("fade_in_s", J::real(f.fadeIn / 10.0));
    j.set("fade_out_s", J::real(f.fadeOut / 10.0));
    j.set("trims", fmTrims(i));  // since v0.3.3
    arr.push(j);
  }
  return arr;
}

J inputs()
{
  J arr = J::arr();
  for (int i = 0; i < MAX_EXPOS; ++i) {
    const ExpoData& e = g_model.expoData[i];
    if (!EXPO_VALID(&e)) break;
    J j = J::obj();
    j.set("line", i + 1);
    j.set("input", (long)e.chn + 1);
    j.set("input_name", FSTR(g_model.inputNames[e.chn]));
    j.set("name", FSTR(e.name));
    j.set("source", sourceRef(e.srcRaw, tok(S.expo, "srcRaw", &e)));
    j.set("weight", valueRef(S.expo, "weight", &e, "%"));
    j.set("offset", valueRef(S.expo, "offset", &e, "%"));
    j.set("curve", curveRef(S.expo, &e.curve, e.curve));
    j.set("switch", switchRef(e.swtch, tok(S.expo, "swtch", &e)));
    j.set("flight_modes", fmMask(e.flightModes));
    static const char* sides[] = {"none", "positive", "negative", "both"};
    j.set("side", sides[e.mode & 3]);
    j.set("trim", inputTrim(e));  // since v0.3.3
    arr.push(j);
  }
  return arr;
}

template <class M>
static auto delayPrecOf(const M& m, int) -> decltype(m.delayPrec, int())
{
  return m.delayPrec;
}
template <class M>
static int delayPrecOf(const M&, long)
{
  return 0;
}

J mixes()
{
  J arr = J::arr();
  for (int i = 0; i < MAX_MIXERS; ++i) {
    const MixData& x = g_model.mixData[i];
    if (x.srcRaw == 0) break;
    J j = J::obj();
    j.set("line", i + 1);
    j.set("channel", (long)x.destCh + 1);
    j.set("channel_name", FSTR(g_model.limitData[x.destCh].name));
    j.set("name", FSTR(x.name));
    j.set("source", sourceRef(x.srcRaw, tok(S.mix, "srcRaw", &x)));
    j.set("weight", valueRef(S.mix, "weight", &x, "%"));
    j.set("offset", valueRef(S.mix, "offset", &x, "%"));
    j.set("curve", curveRef(S.mix, &x.curve, x.curve));
    j.set("op", tok(S.mix, "mltpx", &x));
    j.set("switch", switchRef(x.swtch, tok(S.mix, "swtch", &x)));
    j.set("flight_modes", fmMask(x.flightModes));
    j.set("include_trim", x.carryTrim == 0);
    const double sp = x.speedPrec ? 100.0 : 10.0;
    const double dp = delayPrecOf(x, 0) ? 100.0 : 10.0;
    j.set("slow_up_s", J::real(x.speedUp / sp));
    j.set("slow_down_s", J::real(x.speedDown / sp));
    j.set("delay_up_s", J::real(x.delayUp / dp));
    j.set("delay_down_s", J::real(x.delayDown / dp));
    j.set("warning", (long)x.mixWarn);
    arr.push(j);
  }
  return arr;
}

J outputs()
{
  J arr = J::arr();
  bool used[MAX_OUTPUT_CHANNELS] = {false};
  for (int i = 0; i < MAX_MIXERS; ++i) {
    if (g_model.mixData[i].srcRaw == 0) break;
    if (g_model.mixData[i].destCh < MAX_OUTPUT_CHANNELS) used[g_model.mixData[i].destCh] = true;
  }
  for (int i = 0; i < MAX_OUTPUT_CHANNELS; ++i) {
    const LimitData& l = g_model.limitData[i];
    // a name alone doesn't change what the channel does
    LimitData z = l;
    memset(z.name, 0, sizeof(z.name));
    bool nondefault = !yaml_is_zero((uint8_t*)&z, 0, sizeof(z) * 8);
    if (!used[i] && !nondefault) continue;
    J j = J::obj();
    j.set("channel", i + 1);
    j.set("name", FSTR(l.name));
    j.set("min", valueRef(S.limit, "min", &l, "%", -100, 0.1));
    j.set("max", valueRef(S.limit, "max", &l, "%", 100, 0.1));
    j.set("subtrim", valueRef(S.limit, "offset", &l, "%", 0, 0.1));
    j.set("ppm_center_us", (long)(1500 + l.ppmCenter));
    j.set("symmetrical", (bool)l.symetrical);
    j.set("reversed", (bool)l.revert);
    J c = J::obj();
    c.set("value", (long)l.curve);
    c.set("text", l.curve ? uiText(getCurveString(l.curve)) : std::string());
    j.set("curve", c);
    j.set("mixed", used[i]);
    arr.push(j);
  }
  return arr;
}

// Since v0.3.5: the model's curves (Model -> Curves), as the radio loaded them.
// Every curve EdgeTX counts as used (isCurveUsed(): a header or a point that
// isn't zero). Points are EdgeTX's own storage: y for every point; x for a
// custom curve's inner points; a standard curve's x are evenly spaced, as
// getPoint() computes them.
J curves()
{
  loadCurves();
  J arr = J::arr();
  for (int i = 0; i < MAX_CURVES; ++i) {
    if (!isCurveUsed(i)) continue;
    const CurveHeader& h = g_model.curves[i];
    const bool custom = h.type == CURVE_TYPE_CUSTOM;
    const int n = 5 + h.points;
    const int8_t* pts = curveAddress(i);
    J j = J::obj();
    j.set("index", i + 1);
    j.set("name", FSTR(h.name));
    j.set("text", uiText(getCurveString(i + 1)));
    j.set("type", custom ? "custom" : "standard");
    j.set("smooth", (bool)h.smooth);
    J p = J::arr();
    for (int k = 0; k < n; ++k) {
      J q = J::obj();
      double x = (custom && k > 0 && k < n - 1) ? pts[n + k - 1]
                                                : -100.0 + 200.0 * k / (n - 1);
      q.set("x", J::real(std::round(x * 10) / 10));
      q.set("y", (long)pts[k]);
      p.push(q);
    }
    j.set("points", p);
    arr.push(j);
  }
  return arr;
}

J logicalSwitches()
{
  J arr = J::arr();
  for (int i = 0; i < MAX_LOGICAL_SWITCHES; ++i) {
    const LogicalSwitchData& l = g_model.logicalSw[i];
    if (l.func == LS_FUNC_NONE) continue;
    J j = J::obj();
    j.set("index", i + 1);
    j.set("func", tok(S.ls, "func", &l));
    j.set("def", tok(S.ls, "def", &l));
    switch (lswFamily(l.func)) {
      case LS_FAMILY_BOOL:
      case LS_FAMILY_STICKY:
        j.set("v1", switchRef(l.v1, ""));
        j.set("v2", switchRef(l.v2, ""));
        break;
      case LS_FAMILY_EDGE:
        j.set("v1", switchRef(l.v1, ""));
        break;
      case LS_FAMILY_COMP:
        j.set("v1", sourceRef(l.v1, ""));
        j.set("v2", sourceRef(l.v2, ""));
        break;
      case LS_FAMILY_TIMER:
        break;
      default:  // LS_FAMILY_OFS: source vs value (raw units of the source)
        j.set("v1", sourceRef(l.v1, ""));
        j.set("v2", (long)l.v2);
        break;
    }
    j.set("and_switch", switchRef(l.andsw, tok(S.ls, "andsw", &l)));
    j.set("delay_s", J::real(l.delay / 10.0));
    j.set("duration_s", J::real(l.duration / 10.0));
    arr.push(j);
  }
  return arr;
}

J specialFunctions(const CustomFunctionData* fns = g_model.customFn)
{
  J arr = J::arr();
  for (int i = 0; i < MAX_SPECIAL_FUNCTIONS; ++i) {
    const CustomFunctionData& f = fns[i];
    if (f.isEmpty()) continue;
    J j = J::obj();
    j.set("index", i + 1);
    j.set("switch", switchRef(f.swtch, tok(S.cfn, "swtch", &f)));
    j.set("func", tok(S.cfn, "func", &f));
    j.set("def", tok(S.cfn, "def", &f));
    j.set("enabled", (bool)CFN_ACTIVE(&f));
    arr.push(j);
  }
  return arr;
}

J globalVars()
{
  J arr = J::arr();
  for (int i = 0; i < MAX_GVARS; ++i) {
    const GVarData& g = g_model.gvars[i];
    std::string name = FSTR(g.name);
    J vals = J::arr();
    bool any = !name.empty();
    for (int f = 0; f < MAX_FLIGHT_MODES; ++f) {
      gvar_t v = g_model.flightModeData[f].gvars[i];
      J x = J::obj();
      x.set("fm", f);
      if (f == 0 || v <= GVAR_MAX) {
        x.set("value", J::real(g.prec ? v / 10.0 : (double)v));
        if (v != 0) any = true;
      } else {
        // > GVAR_MAX: use the value of another flight mode (gvars.cpp)
        int o = v - GVAR_MAX - 1;
        if (o >= f) o++;
        if (o == 0) continue;  // default: same as FM0
        x.set("uses_fm", (long)o);
        any = true;
      }
      vals.push(x);
    }
    if (!any) continue;
    J j = J::obj();
    j.set("index", i + 1);
    j.set("name", name);
    j.set("unit", g.unit == 1 ? "%" : "");
    j.set("prec", (long)g.prec);
    j.set("values", vals);
    arr.push(j);
  }
  return arr;
}

// Start-up switch warnings: the "switchWarning" array (one 2-bit "pos" enum
// per switch, element index = switch index), read through the schema.
J switchWarnings()
{
  J arr = J::arr();
  uint32_t ofs = 0;
  const YamlNode* n = findAttr(S.model, "switchWarning", ofs);
  if (!n || n->type != YDT_ARRAY) return arr;
  uint32_t pofs = 0;
  const YamlNode* pos = findAttr(n, "pos", pofs);
  if (!pos || pos->type != YDT_ENUM) return arr;
  for (int i = 0; i < (int)n->elmts && i < switchGetMaxSwitches(); ++i) {
    // yaml_get_bits() wants the bit offset within the first byte
    uint32_t b = ofs + (uint32_t)i * n->size + pofs;
    uint32_t v = yaml_get_bits((uint8_t*)&g_model + (b >> 3), b & 7, pos->size);
    if (!v) continue;  // no warning for this switch
    const char* e = yaml_output_enum(v, pos->u._enum.choices);
    char name[32] = {0};
    getSwitchName(name, i);
    J w = J::obj();
    w.set("switch", uiText(name));
    w.set("position", e ? e : std::to_string(v));
    arr.push(w);
  }
  return arr;
}

// ---------------------------------------------------------------- screens
//
// Main-view layouts/widgets (color radios) and telemetry screens (128x64)
// are read from EdgeTX's own writer output of the loaded model: their
// in-memory layout differs a lot between versions (fixed arrays in 2.10/2.11,
// std::string/std::vector in 2.12), the writer format does not. Source tokens
// are turned back into sources by EdgeTX's own reader (r_mixSrcRaw, reached
// through a schema node that uses it).

struct WNode {
  std::string key, value;
  std::vector<WNode> kids;
  const WNode* get(const std::string& k) const
  {
    for (auto& c : kids)
      if (c.key == k) return &c;
    return nullptr;
  }
  std::string val(const std::string& k) const
  {
    const WNode* c = get(k);
    return c ? c->value : std::string();
  }
};

// Parse EdgeTX writer output (3-space indents, "key: value" / "key: " /
// "N:"; list items " -" are skipped, none occur in the screen sections).
WNode parseWriterText(const std::string& text)
{
  WNode root;
  std::vector<std::pair<int, WNode*>> stack{{-1, &root}};
  size_t pos = 0;
  while (pos < text.size()) {
    size_t e = text.find('\n', pos);
    std::string line = text.substr(pos, e == std::string::npos ? std::string::npos : e - pos);
    pos = e == std::string::npos ? text.size() : e + 1;
    if (!line.empty() && line.back() == '\r') line.pop_back();
    size_t ind = line.find_first_not_of(' ');
    if (ind == std::string::npos || line[ind] == '-') continue;
    std::string body = line.substr(ind);
    size_t c = body.find(':');
    if (c == std::string::npos) continue;
    WNode n;
    n.key = body.substr(0, c);
    std::string v = body.substr(c + 1);
    while (!v.empty() && v[0] == ' ') v.erase(0, 1);
    while (!v.empty() && v.back() == ' ') v.pop_back();
    if (v.size() >= 2 && v.front() == '"' && v.back() == '"') v = v.substr(1, v.size() - 2);
    n.value = v;
    while (stack.size() > 1 && stack.back().first >= (int)ind) stack.pop_back();
    WNode* parent = stack.back().second;
    parent->kids.push_back(n);
    stack.push_back({(int)ind, &parent->kids.back()});
  }
  return root;
}

// numbered children ("0:", "1:", ...) in order
std::vector<std::pair<int, const WNode*>> indexed(const WNode* n)
{
  std::vector<std::pair<int, const WNode*>> v;
  if (!n) return v;
  for (auto& c : n->kids)
    if (!c.key.empty() && std::all_of(c.key.begin(), c.key.end(), ::isdigit))
      v.push_back({atoi(c.key.c_str()), &c});
  return v;
}

J sourceFromToken(const std::string& raw)
{
  const YamlNode* n = Schema::sub(S.swash, "collectiveSource");
  if (!n || n->type != YDT_UNSIGNED || !n->u._cust.cust_to_uint) {
    J j = J::obj();
    j.set("raw", raw);
    return j;
  }
  mixsrc_t src = (mixsrc_t)n->u._cust.cust_to_uint(n, raw.c_str(), (uint8_t)raw.size());
  return sourceRef(src, raw);
}

J optionsJson(const WNode* opts, const char* key)
{
  J arr = J::arr();
  for (auto& o : indexed(opts)) {
    J x = J::obj();
    x.set(key, (long)o.first + 1);
    std::string type = o.second->val("type");
    if (type == "None") continue;  // unset slot (2.12 writes them for layouts)
    x.set("type", type);
    const WNode* v = o.second->get("value");
    std::string raw = v && !v->kids.empty() ? v->kids[0].value : std::string();
    x.set("raw", raw);
    if (type == "Source") x.set("source", sourceFromToken(raw));
    arr.push(x);
  }
  return arr;
}

J zonesJson(const WNode* zones)
{
  J arr = J::arr();
  for (auto& z : indexed(zones)) {
    J x = J::obj();
    x.set("zone", (long)z.first + 1);
    x.set("widget", z.second->val("widgetName"));
    const WNode* wd = z.second->get("widgetData");
    x.set("options", optionsJson(wd ? wd->get("options") : nullptr, "option"));
    arr.push(x);
  }
  return arr;
}

// ---------------------------------------------------------------- telemetry sensors

// Telemetry protocols the model's enabled modules speak. EdgeTX picks the
// protocol at runtime from the module driver (multi.cpp, crossfire.cpp, ...),
// not from the model, so this maps module type / Multi RF protocol to the
// protocol whose setTelemetryValue() call discovers the sensors.
struct SensorProto {
  const char* name;
  int proto;
};

std::vector<SensorProto> modelSensorProtocols()
{
  std::vector<SensorProto> v;
  auto add = [&](const char* n, int p) {
    for (auto& x : v)
      if (x.proto == p) return;
    v.push_back({n, p});
  };
  for (int i = 0; i < NUM_MODULES; ++i) {
    const ModuleData& md = g_model.moduleData[i];
    switch (md.type) {
#if defined(MULTIMODULE)
      case MODULE_TYPE_MULTIMODULE:
        switch (md.multi.rfProtocol) {
          case MODULE_SUBTYPE_MULTI_DSM2: add("spektrum", PROTOCOL_TELEMETRY_SPEKTRUM); break;
          case MODULE_SUBTYPE_MULTI_FRSKY: add("frsky_d", PROTOCOL_TELEMETRY_FRSKY_D); break;
          case MODULE_SUBTYPE_MULTI_FRSKYX:
          case MODULE_SUBTYPE_MULTI_FRSKYX2:
          case MODULE_SUBTYPE_MULTI_FRSKY_R9: add("frsky_sport", PROTOCOL_TELEMETRY_FRSKY_SPORT); break;
          default: break;
        }
        break;
#endif
#if defined(CROSSFIRE)
      case MODULE_TYPE_CROSSFIRE: add("crossfire", PROTOCOL_TELEMETRY_CROSSFIRE); break;
#endif
#if defined(GHOST)
      case MODULE_TYPE_GHOST: add("ghost", PROTOCOL_TELEMETRY_GHOST); break;
#endif
      default: break;
    }
  }
  return v;
}

std::string hex4(uint16_t id)
{
  char b[8];
  snprintf(b, sizeof(b), "%04X", id);
  return b;
}

const char* unitText(uint8_t unit)
{
  return unit <= UNIT_MAX ? (const char*)STR_VTELEMUNIT[unit] : "";
}

// What EdgeTX's own discovery (setTelemetryValue -> <proto>SetDefault) would
// create for this sensor's id/subId/instance. Run on the sensor's slot and
// restored afterwards. Unknown ids get the 4-digit hex id as label
// (TelemetrySensor::init(uint16_t)).
//
// Only protocols whose SetDefault looks the id up with a bounded table search
// (Spektrum, FrSky S.Port, FrSky D) are run. crossfireSetDefault and
// ghostSetDefault index their tables by id/subId unchecked: EdgeTX only calls
// them with ids its decoder produced, and a sensor discovered by another
// module (a model with Multi + CRSF) reads past the table (crashed 2.10.6).
// For those only "protocol" is reported.
J discoveredAs(int idx, const SensorProto& p)
{
  TelemetrySensor saved;
  memcpy((void*)&saved, (const void*)&g_model.telemetrySensors[idx], sizeof(saved));
  TelemetrySensor& s = g_model.telemetrySensors[idx];
  uint16_t id = saved.id;
  uint8_t subId = saved.subId, instance = saved.instance;
  memset((void*)&s, 0, sizeof(s));
  bool ran = true;
  switch (p.proto) {
#if defined(MULTIMODULE)
    case PROTOCOL_TELEMETRY_SPEKTRUM: spektrumSetDefault(idx, id, subId, instance); break;
    case PROTOCOL_TELEMETRY_FRSKY_SPORT: frskySportSetDefault(idx, id, subId, instance); break;
    case PROTOCOL_TELEMETRY_FRSKY_D: frskyDSetDefault(idx, id); break;
#endif
    default: ran = false; break;
  }
  J j = J::obj();
  j.set("protocol", p.name);
  if (ran) {
    std::string l = FSTR(s.label);
    j.set("label", l);
    j.set("known", l != hex4(id));
    J u = J::obj();
    u.set("raw", (long)s.unit);
    u.set("text", unitText(s.unit));
    j.set("unit", u);
    j.set("prec", (long)s.prec);
  }
  memcpy((void*)&g_model.telemetrySensors[idx], (const void*)&saved, sizeof(saved));
  return j;
}

J telemetrySensors()
{
  static const char* formulas[] = {"add", "average", "min", "max", "multiply",
                                   "totalize", "cell", "consumption", "dist"};
  auto protos = modelSensorProtocols();
  J sensors = J::arr();
  for (int i = 0; i < MAX_TELEMETRY_SENSORS; ++i) {
    const TelemetrySensor& t = g_model.telemetrySensors[i];
    std::string l = FSTR(t.label);
    if (l.empty()) continue;
    J s = J::obj();
    s.set("index", i + 1);
    s.set("label", l);
    bool calc = t.type == TELEM_TYPE_CALCULATED;
    s.set("type", calc ? "calculated" : "custom");
    J u = J::obj();
    u.set("raw", (long)t.unit);
    u.set("text", unitText(t.unit));
    s.set("unit", u);
    s.set("prec", (long)t.prec);
    s.set("logs", (bool)t.logs);
    s.set("persistent", (bool)t.persistent);
    s.set("filter", (bool)t.filter);
    s.set("auto_offset", (bool)t.autoOffset);
    s.set("only_positive", (bool)t.onlyPositive);
    // CSV column EdgeTX's logs.cpp writeHeader() gives this sensor
    if (t.logs) {
      uint8_t unit = t.unit == UNIT_CELLS ? (uint8_t)UNIT_VOLTS : t.unit;
      std::string col = l.substr(0, TELEM_LABEL_LEN);
      if (UNIT_RAW < unit && unit < UNIT_FIRST_VIRTUAL)
        col += "(" + std::string(unitText(unit)).substr(0, 3) + ")";
      s.set("log_column", col);
    } else {
      s.set("log_column", J::null());
    }
    if (calc) {
      uint8_t f = t.formula;
      s.set("formula", f <= TELEM_FORMULA_DIST ? formulas[f] : "?");
      J src = J::arr();
      auto ref = [&](int v) {  // 1-based slot, 0 = none, negative = subtracted
        J r = J::obj();
        int k = v < 0 ? -v : v;
        r.set("index", (long)k);
        std::string sl = k >= 1 && k <= MAX_TELEMETRY_SENSORS
                             ? FSTR(g_model.telemetrySensors[k - 1].label)
                             : std::string();
        r.set("label", sl);
        r.set("exists", !sl.empty());
        if (v < 0) r.set("negated", true);
        src.push(r);
      };
      switch (f) {
        case TELEM_FORMULA_CELL:
          if (t.cell.source) ref(t.cell.source);
          s.set("cell_index", (long)t.cell.index);
          break;
        case TELEM_FORMULA_CONSUMPTION:
        case TELEM_FORMULA_TOTALIZE:
          if (t.consumption.source) ref(t.consumption.source);
          break;
        case TELEM_FORMULA_DIST:
          if (t.dist.gps) ref(t.dist.gps);
          if (t.dist.alt) ref(t.dist.alt);
          break;
        default:
          for (int k = 0; k < 4; ++k)
            if (t.calc.sources[k]) ref(t.calc.sources[k]);
          break;
      }
      s.set("sources", src);
    } else {
      s.set("id", (long)t.id);
      s.set("id_hex", "0x" + hex4(t.id));
      s.set("sub_id", (long)t.subId);
      s.set("instance", (long)t.instance);
      s.set("ratio", (long)t.custom.ratio);
      s.set("offset", (long)t.custom.offset);
      J d = J::arr();
      for (auto& p : protos) d.push(discoveredAs(i, p));
      s.set("discovered_as", d);
    }
    sensors.push(s);
  }
  return sensors;
}

void screensJson(J& m)
{
  WNode root = parseWriterText(currentModelText());
  J screens = J::arr();
  for (auto& sc : indexed(root.get("screenData"))) {
    J x = J::obj();
    x.set("screen", (long)sc.first + 1);
    x.set("layout", sc.second->val("LayoutId"));
    const WNode* ld = sc.second->get("layoutData");
    x.set("zones", zonesJson(ld ? ld->get("zones") : nullptr));
    x.set("layout_options", optionsJson(ld ? ld->get("options") : nullptr, "option"));
    screens.push(x);
  }
  m.set("screens", screens);
  const WNode* tb = root.get("topbarData");
  J top = J::obj();
  top.set("zones", zonesJson(tb ? tb->get("zones") : nullptr));
  m.set("topbar", top);

  J tele = J::arr();
  for (auto& sc : indexed(root.get("screens"))) {
    J x = J::obj();
    x.set("screen", (long)sc.first + 1);
    std::string type = sc.second->val("type");
    x.set("type", type);
    const WNode* u = sc.second->get("u");
    J lines = J::arr(), bars = J::arr();
    for (auto& ln : indexed(u ? u->get("lines") : nullptr)) {
      J l = J::obj();
      l.set("line", (long)ln.first + 1);
      J srcs = J::arr();
      for (auto& sv : indexed(ln.second->get("sources"))) {
        J so = J::obj();
        so.set("column", (long)sv.first + 1);
        so.set("source", sourceFromToken(sv.second->val("val")));
        srcs.push(so);
      }
      l.set("sources", srcs);
      lines.push(l);
    }
    for (auto& b : indexed(u ? u->get("bars") : nullptr)) {
      J l = J::obj();
      l.set("bar", (long)b.first + 1);
      l.set("source", sourceFromToken(b.second->val("source")));
      l.set("min_raw", b.second->val("barMin"));
      l.set("max_raw", b.second->val("barMax"));
      bars.push(l);
    }
    x.set("lines", lines);
    x.set("bars", bars);
    const WNode* sp = u ? u->get("script") : nullptr;
    x.set("script", sp ? J::str(sp->val("file")) : J::null());
    tele.push(x);
  }
  m.set("telemetry_screens", tele);
}

J describeModel(const std::string& path, const FileResult& r,
                const std::map<int, MultiProto>& multi, bool haveMulti)
{
  J m = J::obj();
  m.set("file", path);
  m.set("kind", "model");
  m.set("semver", r.semver);
  m.set("loaded", r.loadOk);
  m.set("lint", lintJson(r));
  if (!r.loadOk) return m;

  m.set("name", FSTR(g_model.header.name));
#if ETX_VERSION_NUM >= 21000 && defined(COLORLCD)
  m.set("labels", FSTR(g_model.header.labels));
  m.set("bitmap", FSTR(g_model.header.bitmap));
#endif
  m.set("modules", modules(multi, haveMulti));
  m.set("trainer_mode", tok(S.trainer, "mode", &g_model.trainerData));
  m.set("timers", timers());
  m.set("flight_modes", flightModes());
  m.set("inputs", inputs());
  m.set("mixes", mixes());
  m.set("outputs", outputs());
  m.set("curves", curves());
  trimFacts(m);  // since v0.3.3: trim_settings, trim_test, trims
  m.set("logical_switches", logicalSwitches());
  m.set("special_functions", specialFunctions());
  m.set("global_variables", globalVars());
  m.set("throttle_warning_disabled", (bool)g_model.disableThrottleWarning);
  // deprecated: always "" (switchWarningState is a read-only legacy key);
  // kept for schema 1, use switch_warnings
  m.set("switch_warning", "");
  m.set("switch_warnings", switchWarnings());
  {
    J a = J::obj();
    a.set("disabled", (bool)g_model.disableTelemetryWarning);
    a.set("warning", (long)g_model.rfAlarms.warning);
    a.set("critical", (long)g_model.rfAlarms.critical);
    m.set("rssi_alarms", a);
  }
  m.set("telemetry_sensors", telemetrySensors());
  screensJson(m);
  m.set("extended_limits", (bool)g_model.extendedLimits);
  m.set("helicopter", g_model.swashR.type != SWASH_TYPE_NONE);
  return m;
}

J describeRadio(const std::string& path, const FileResult& r)
{
  J m = J::obj();
  m.set("file", path);
  m.set("kind", "radio");
  m.set("semver", r.semver);
  m.set("loaded", r.loadOk);
  m.set("lint", lintJson(r));
  if (!r.loadOk) return m;
  m.set("board", FLAVOUR);
  m.set("stick_mode", (long)g_eeGeneral.stickMode + 1);
  m.set("inactivity_timer_min", (long)g_eeGeneral.inactivityTimer);
  // global functions: same shape and writer tokens as a model's special
  // functions (the radio's customFn uses the same node table)
  m.set("global_functions", specialFunctions(g_eeGeneral.customFn));
  {
    // trainer mapping: mix[i] is the instructor's stick i in EdgeTX's
    // channel order (Rud, Ele, Thr, Ail)
    const YamlNode* rn = get_radiodata_nodes();
    const YamlNode* tr = childArray(rn, "trainer");
    const YamlNode* mixn = tr ? childArray(tr, "mix") : nullptr;
    J arr = J::arr();
    for (int i = 0; i < 4; ++i) {
      const TrainerMix& t = g_eeGeneral.trainer.mix[i];
      J x = J::obj();
      x.set("stick", (long)i);
      x.set("stick_text", uiText(getMainControlLabel(i)));
      x.set("student_channel", (long)t.srcChn + 1);
      x.set("mode", mixn ? tok(mixn, "mode", &t) : std::to_string(t.mode));
      x.set("weight", (long)t.studWeight);
      arr.push(x);
    }
    m.set("trainer_mix", arr);
  }
  J sw = J::arr();
  static const char* types[] = {"none", "toggle", "2pos", "3pos"};
  for (int i = 0; i < switchGetMaxSwitches(); ++i) {
#if defined(SWITCH_CONFIG)
    int t = SWITCH_CONFIG(i);
#else
    int t = g_model.getSwitchType(i);
#endif
    char name[32] = {0};
    getSwitchName(name, i);
    J s = J::obj();
    s.set("name", uiText(name));
    s.set("type", t >= 0 && t < 4 ? types[t] : "?");
    sw.push(s);
  }
  m.set("switches", sw);
  J pots = J::arr();
  for (int i = 0; i < adcGetMaxInputs(ADC_INPUT_FLEX); ++i) {
    J p = J::obj();
    p.set("index", i + 1);
    p.set("name", uiText(analogGetCanonicalName(ADC_INPUT_FLEX, i)));
    p.set("label", uiText(getPotLabel(i)));
    // since v0.3.2: fitted or not, and what kind (EdgeTX's own config macros)
    bool avail = IS_POT_AVAILABLE(i);
    p.set("available", avail);
    p.set("type", !avail                     ? "none"
                  : IS_POT_MULTIPOS(i)       ? "multipos"
                  : IS_SLIDER(i)             ? "slider"
                  : IS_POT_WITHOUT_DETENT(i) ? "pot"
                                             : "pot_center");
    pots.push(p);
  }
  m.set("pots", pots);
  return m;
}

bool isRadioFile(const std::string& path)
{
  auto s = path.find_last_of('/');
  std::string b = s == std::string::npos ? path : path.substr(s + 1);
  for (auto& c : b) c = (char)tolower((unsigned char)c);
  return b == "radio.yml";
}

}  // namespace

int describeFiles(FILE* out, const std::vector<std::string>& files, const DescribeOptions& opt)
{
  S.init();
  std::map<int, MultiProto> multi;
  bool haveMulti = !opt.multiFile.empty();
  if (haveMulti) {
    std::ifstream f(opt.multiFile);
    if (!f) {
      fprintf(stderr, "edgetx-lint: cannot read --multi file %s\n", opt.multiFile.c_str());
      return 2;
    }
    multi = loadMulti(opt.multiFile);
  }

  Options lo;
  lo.format = "json";

  J doc = J::obj();
  doc.set("schema", 1);
  J tool = J::obj();
  tool.set("name", "edgetx-lint");
  tool.set("version", LINT_VERSION);
  tool.set("radio", LINT_RADIO);
  tool.set("edgetx", LINT_EDGETX_TAG);
  doc.set("tool", tool);
  // Widgets compiled into this EdgeTX build (colour radios). A zone's stored
  // widget name must equal one of these or a Lua widget's name exactly, or
  // the radio leaves the zone empty (getWidgetFactory() uses strcmp).
  {
    J w = J::arr();
#if defined(COLORLCD)
    for (auto* f : ETX_REGISTERED_WIDGETS()) w.push(J::str(f->getName()));
#endif
    doc.set("builtin_widgets", w);
  }

  int errors = 0, warnings = 0;
  auto count = [&](const FileResult& r) {
    for (auto& f : r.findings) {
      if (f.sev == Severity::Error) errors++;
      else if (f.sev == Severity::Warning) warnings++;
    }
  };

  // radio settings first: switch names/types and pot labels depend on them
  J radio = J::null();
  bool radioSeen = false;
  for (auto& f : files) {
    if (!isRadioFile(f)) continue;
    if (radioSeen) {
      fprintf(stderr, "edgetx-lint: describe takes at most one radio.yml\n");
      return 2;
    }
    radioSeen = true;
    Options ro = lo;
    ro.forceType = "radio";
    FileResult r = lintFile(f, ro);
    count(r);
    radio = describeRadio(f, r);
  }
  if (!radioSeen) generalDefault();
  doc.set("radio", radio);

  J models = J::arr();
  for (auto& f : files) {
    if (isRadioFile(f)) continue;
    Options mo = lo;
    mo.forceType = "model";
    FileResult r = lintFile(f, mo);
    count(r);
    models.push(describeModel(f, r, multi, haveMulti));
  }
  doc.set("models", models);

  std::string o;
  doc.dump(o, 0, opt.pretty);
  o += '\n';
  fwrite(o.data(), 1, o.size(), out);
  return errors || (opt.strict && warnings) ? 1 : 0;
}
