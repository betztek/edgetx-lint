// edgetx-lint: small JSON parser for simulate scenarios (RFC 8259 subset:
// no surrogate-pair decoding beyond UTF-8 passthrough of \uXXXX < 0x800).
#include "json.h"

#include <cstring>

namespace {

struct P {
  const std::string& t;
  size_t i = 0;
  std::string err;

  int line() const
  {
    int n = 1;
    for (size_t k = 0; k < i && k < t.size(); ++k)
      if (t[k] == '\n') n++;
    return n;
  }
  bool fail(const std::string& m)
  {
    if (err.empty()) err = "line " + std::to_string(line()) + ": " + m;
    return false;
  }
  void ws()
  {
    while (i < t.size() && (t[i] == ' ' || t[i] == '\t' || t[i] == '\n' || t[i] == '\r')) i++;
  }
  bool lit(const char* w)
  {
    size_t n = strlen(w);
    if (t.compare(i, n, w) != 0) return false;
    i += n;
    return true;
  }
  bool str(std::string& o)
  {
    if (t[i] != '"') return fail("expected string");
    i++;
    while (i < t.size() && t[i] != '"') {
      char c = t[i++];
      if (c != '\\') { o += c; continue; }
      if (i >= t.size()) break;
      char e = t[i++];
      switch (e) {
        case '"': o += '"'; break;
        case '\\': o += '\\'; break;
        case '/': o += '/'; break;
        case 'b': o += '\b'; break;
        case 'f': o += '\f'; break;
        case 'n': o += '\n'; break;
        case 'r': o += '\r'; break;
        case 't': o += '\t'; break;
        case 'u': {
          if (i + 4 > t.size()) return fail("bad \\u escape");
          unsigned v = strtoul(t.substr(i, 4).c_str(), nullptr, 16);
          i += 4;
          if (v < 0x80) o += (char)v;
          else if (v < 0x800) { o += (char)(0xC0 | (v >> 6)); o += (char)(0x80 | (v & 0x3F)); }
          else { o += (char)(0xE0 | (v >> 12)); o += (char)(0x80 | ((v >> 6) & 0x3F)); o += (char)(0x80 | (v & 0x3F)); }
          break;
        }
        default: return fail("bad escape");
      }
    }
    if (i >= t.size()) return fail("unterminated string");
    i++;
    return true;
  }
  bool val(J& o, int depth)
  {
    if (depth > 64) return fail("nesting too deep");
    ws();
    if (i >= t.size()) return fail("unexpected end");
    char c = t[i];
    if (c == '{') {
      o = J::obj();
      i++;
      ws();
      if (i < t.size() && t[i] == '}') { i++; return true; }
      for (;;) {
        ws();
        std::string k;
        if (i >= t.size() || !str(k)) return fail("expected key");
        ws();
        if (i >= t.size() || t[i] != ':') return fail("expected ':'");
        i++;
        J v;
        if (!val(v, depth + 1)) return false;
        if (jget(o, k)) return fail("duplicate key \"" + k + "\"");
        o.kv.emplace_back(k, std::move(v));
        ws();
        if (i < t.size() && t[i] == ',') { i++; continue; }
        if (i < t.size() && t[i] == '}') { i++; return true; }
        return fail("expected ',' or '}'");
      }
    }
    if (c == '[') {
      o = J::arr();
      i++;
      ws();
      if (i < t.size() && t[i] == ']') { i++; return true; }
      for (;;) {
        J v;
        if (!val(v, depth + 1)) return false;
        o.a.push_back(std::move(v));
        ws();
        if (i < t.size() && t[i] == ',') { i++; continue; }
        if (i < t.size() && t[i] == ']') { i++; return true; }
        return fail("expected ',' or ']'");
      }
    }
    if (c == '"') { o = J::str(""); return str(o.s); }
    if (lit("true")) { o = J::boolean(true); return true; }
    if (lit("false")) { o = J::boolean(false); return true; }
    if (lit("null")) { o = J::null(); return true; }
    if (c == '-' || (c >= '0' && c <= '9')) {
      const char* b = t.c_str() + i;
      char* e = nullptr;
      strtod(b, &e);
      if (e == b) return fail("bad number");
      o = J();
      o.t = J::Num;
      o.s.assign(b, e - b);
      i += e - b;
      return true;
    }
    return fail(std::string("unexpected '") + c + "'");
  }
};

}  // namespace

bool jsonParse(const std::string& text, J& out, std::string& err)
{
  P p{text};
  if (!p.val(out, 0)) { err = p.err; return false; }
  p.ws();
  if (p.i != text.size()) { p.fail("trailing data"); err = p.err; return false; }
  return true;
}
