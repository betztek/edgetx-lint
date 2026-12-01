// edgetx-lint: minimal ordered JSON value, writer and parser (no EdgeTX
// headers here). Used by describe (output) and simulate (scenarios, output).
#pragma once

#include <cstdio>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

inline std::string jstr(const std::string& s)
{
  std::string o = "\"";
  for (unsigned char c : s) {
    switch (c) {
      case '"': o += "\\\""; break;
      case '\\': o += "\\\\"; break;
      case '\n': o += "\\n"; break;
      case '\r': o += "\\r"; break;
      case '\t': o += "\\t"; break;
      default:
        if (c < 0x20) {
          char b[8];
          snprintf(b, sizeof(b), "\\u%04x", c);
          o += b;
        } else
          o += (char)c;
    }
  }
  return o + "\"";
}

// Minimal ordered JSON value
struct J {
  enum T { Null, Bool, Num, Str, Arr, Obj } t = Null;
  bool b = false;
  std::string s;  // number text or string
  std::vector<std::pair<std::string, J>> kv;
  std::vector<J> a;

  static J null() { return J(); }
  static J boolean(bool v) { J j; j.t = Bool; j.b = v; return j; }
  static J num(long v) { J j; j.t = Num; j.s = std::to_string(v); return j; }
  static J real(double v)
  {
    J j;
    j.t = Num;
    char b[32];
    snprintf(b, sizeof(b), "%.6g", v);
    j.s = b;
    return j;
  }
  static J str(const std::string& v) { J j; j.t = Str; j.s = v; return j; }
  static J arr() { J j; j.t = Arr; return j; }
  static J obj() { J j; j.t = Obj; return j; }

  J& set(const std::string& k, J v)
  {
    for (auto& p : kv)
      if (p.first == k) { p.second = std::move(v); return *this; }
    kv.emplace_back(k, std::move(v));
    return *this;
  }
  J& set(const std::string& k, const std::string& v) { return set(k, str(v)); }
  J& set(const std::string& k, const char* v) { return set(k, str(v)); }
  J& set(const std::string& k, long v) { return set(k, num(v)); }
  J& set(const std::string& k, int v) { return set(k, num(v)); }
  J& set(const std::string& k, bool v) { return set(k, boolean(v)); }
  J& push(J v) { a.push_back(std::move(v)); return *this; }

  void dump(std::string& o, int ind, bool pretty) const
  {
    auto nl = [&](int d) {
      if (!pretty) return;
      o += '\n';
      o.append(d * 2, ' ');
    };
    switch (t) {
      case Null: o += "null"; break;
      case Bool: o += b ? "true" : "false"; break;
      case Num: o += s; break;
      case Str: o += jstr(s); break;
      case Arr:
        if (a.empty()) { o += "[]"; break; }
        o += '[';
        for (size_t i = 0; i < a.size(); ++i) {
          if (i) o += ',';
          nl(ind + 1);
          a[i].dump(o, ind + 1, pretty);
        }
        nl(ind);
        o += ']';
        break;
      case Obj:
        if (kv.empty()) { o += "{}"; break; }
        o += '{';
        for (size_t i = 0; i < kv.size(); ++i) {
          if (i) o += ',';
          nl(ind + 1);
          o += jstr(kv[i].first);
          o += pretty ? ": " : ":";
          kv[i].second.dump(o, ind + 1, pretty);
        }
        nl(ind);
        o += '}';
        break;
    }
  }
};

// Parse JSON text into a J. Returns false and sets err ("line N: ...") on
// malformed input. Numbers keep their source text in J::s.
bool jsonParse(const std::string& text, J& out, std::string& err);

// Convenience accessors for parsed values
inline const J* jget(const J& o, const std::string& k)
{
  if (o.t != J::Obj) return nullptr;
  for (auto& p : o.kv)
    if (p.first == k) return &p.second;
  return nullptr;
}
inline double jnum(const J& v) { return strtod(v.s.c_str(), nullptr); }
