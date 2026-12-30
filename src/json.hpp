// Detoprox — JSON real (parser + serializador). Reemplaza al antiguo json_parse_min.h.
#pragma once
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace dpx {

struct Json {
  enum Kind { Null, Bool, Num, Str, Arr, Obj } kind = Null;
  bool b = false;
  double n = 0;
  std::string s;
  std::vector<Json> a;
  std::vector<std::pair<std::string, Json>> o;

  static Json null() { return Json(); }
  static Json boolean(bool v) { Json j; j.kind = Bool; j.b = v; return j; }
  static Json num(double v) { Json j; j.kind = Num; j.n = v; return j; }
  static Json str(std::string v) { Json j; j.kind = Str; j.s = std::move(v); return j; }
  static Json arr() { Json j; j.kind = Arr; return j; }
  static Json obj() { Json j; j.kind = Obj; return j; }

  Json& set(const std::string& k, Json v) {
    for (auto& kv : o) if (kv.first == k) { kv.second = std::move(v); return *this; }
    o.emplace_back(k, std::move(v));
    return *this;
  }
  Json& push(Json v) { a.push_back(std::move(v)); return *this; }
  const Json* find(const std::string& k) const {
    for (auto& kv : o) if (kv.first == k) return &kv.second;
    return nullptr;
  }
  Json* findMut(const std::string& k) {
    for (auto& kv : o) if (kv.first == k) return &kv.second;
    return nullptr;
  }
  bool isNull() const { return kind == Null; }

  std::string dump() const { std::string out; write(out); return out; }

  static Json parse(const std::string& text);

 private:
  void write(std::string& out) const {
    switch (kind) {
      case Null: out += "null"; break;
      case Bool: out += b ? "true" : "false"; break;
      case Num: {
        if (!std::isfinite(n)) { out += "null"; break; }
        char buf[40];
        if (n == std::floor(n) && std::fabs(n) < 1e15) std::snprintf(buf, sizeof buf, "%lld", (long long)n);
        else std::snprintf(buf, sizeof buf, "%.15g", n);
        out += buf;
        break;
      }
      case Str: writeStr(out, s); break;
      case Arr: {
        out += '[';
        for (size_t i = 0; i < a.size(); i++) { if (i) out += ','; a[i].write(out); }
        out += ']';
        break;
      }
      case Obj: {
        out += '{';
        for (size_t i = 0; i < o.size(); i++) {
          if (i) out += ',';
          writeStr(out, o[i].first);
          out += ':';
          o[i].second.write(out);
        }
        out += '}';
        break;
      }
    }
  }
  static void writeStr(std::string& out, const std::string& v) {
    out += '"';
    for (unsigned char c : v) {
      switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
          if (c < 0x20) { char buf[8]; std::snprintf(buf, sizeof buf, "\\u%04x", c); out += buf; }
          else out += (char)c;
      }
    }
    out += '"';
  }
};

namespace detail {

inline bool validUtf8(const std::string& s) {
  size_t i = 0, n = s.size();
  while (i < n) {
    unsigned char c = s[i];
    int len = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 0;
    if (!len || i + len > n) return false;
    for (int k = 1; k < len; k++) if (((unsigned char)s[i + k] >> 6) != 2) return false;
    if (len == 2 && c < 0xC2) return false;
    i += len;
  }
  return true;
}

class JsonParser {
 public:
  explicit JsonParser(const std::string& t) : s_(t) {}
  Json run() {
    if (!validUtf8(s_)) err("el cuerpo no es UTF-8 válido");
    Json v = value(0);
    ws();
    if (i_ != s_.size()) err("texto extra después del JSON");
    return v;
  }

 private:
  const std::string& s_;
  size_t i_ = 0;
  [[noreturn]] void err(const std::string& m) { throw std::runtime_error("JSON inválido: " + m + " (posición " + std::to_string(i_) + ")"); }
  void ws() { while (i_ < s_.size() && (s_[i_] == ' ' || s_[i_] == '\t' || s_[i_] == '\n' || s_[i_] == '\r')) i_++; }
  bool lit(const char* w) {
    size_t n = std::char_traits<char>::length(w);
    if (s_.compare(i_, n, w) == 0) { i_ += n; return true; }
    return false;
  }
  Json value(int depth) {
    if (depth > 64) err("anidación demasiado profunda");
    ws();
    if (i_ >= s_.size()) err("fin inesperado");
    char c = s_[i_];
    if (c == '{') {
      i_++;
      Json o = Json::obj();
      ws();
      if (i_ < s_.size() && s_[i_] == '}') { i_++; return o; }
      for (;;) {
        ws();
        if (i_ >= s_.size() || s_[i_] != '"') err("se esperaba el nombre de una clave");
        std::string k = str();
        ws();
        if (i_ >= s_.size() || s_[i_] != ':') err("se esperaba ':'");
        i_++;
        o.set(k, value(depth + 1));
        ws();
        if (i_ < s_.size() && s_[i_] == ',') { i_++; continue; }
        if (i_ < s_.size() && s_[i_] == '}') { i_++; return o; }
        err("se esperaba ',' o '}'");
      }
    }
    if (c == '[') {
      i_++;
      Json a = Json::arr();
      ws();
      if (i_ < s_.size() && s_[i_] == ']') { i_++; return a; }
      for (;;) {
        a.push(value(depth + 1));
        ws();
        if (i_ < s_.size() && s_[i_] == ',') { i_++; continue; }
        if (i_ < s_.size() && s_[i_] == ']') { i_++; return a; }
        err("se esperaba ',' o ']'");
      }
    }
    if (c == '"') return Json::str(str());
    if (lit("true")) return Json::boolean(true);
    if (lit("false")) return Json::boolean(false);
    if (lit("null")) return Json::null();
    if (c == '-' || (c >= '0' && c <= '9')) {
      size_t st = i_;
      if (s_[i_] == '-') i_++;
      if (i_ >= s_.size() || !(s_[i_] >= '0' && s_[i_] <= '9')) err("número inválido");
      if (s_[i_] == '0') i_++; else while (i_ < s_.size() && s_[i_] >= '0' && s_[i_] <= '9') i_++;
      if (i_ < s_.size() && s_[i_] == '.') {
        i_++;
        if (i_ >= s_.size() || !(s_[i_] >= '0' && s_[i_] <= '9')) err("número inválido");
        while (i_ < s_.size() && s_[i_] >= '0' && s_[i_] <= '9') i_++;
      }
      if (i_ < s_.size() && (s_[i_] == 'e' || s_[i_] == 'E')) {
        i_++;
        if (i_ < s_.size() && (s_[i_] == '+' || s_[i_] == '-')) i_++;
        if (i_ >= s_.size() || !(s_[i_] >= '0' && s_[i_] <= '9')) err("número inválido");
        while (i_ < s_.size() && s_[i_] >= '0' && s_[i_] <= '9') i_++;
      }
      return Json::num(std::strtod(s_.substr(st, i_ - st).c_str(), nullptr));
    }
    err(std::string("carácter inesperado '") + c + "'");
  }
  unsigned hex4() {
    if (i_ + 4 > s_.size()) err("escape \\u incompleto");
    unsigned v = 0;
    for (int k = 0; k < 4; k++) {
      char c = s_[i_++];
      v <<= 4;
      if (c >= '0' && c <= '9') v |= c - '0';
      else if (c >= 'a' && c <= 'f') v |= c - 'a' + 10;
      else if (c >= 'A' && c <= 'F') v |= c - 'A' + 10;
      else err("escape \\u inválido");
    }
    return v;
  }
  static void utf8(std::string& o, unsigned cp) {
    if (cp < 0x80) o += (char)cp;
    else if (cp < 0x800) { o += (char)(0xC0 | (cp >> 6)); o += (char)(0x80 | (cp & 0x3F)); }
    else if (cp < 0x10000) { o += (char)(0xE0 | (cp >> 12)); o += (char)(0x80 | ((cp >> 6) & 0x3F)); o += (char)(0x80 | (cp & 0x3F)); }
    else { o += (char)(0xF0 | (cp >> 18)); o += (char)(0x80 | ((cp >> 12) & 0x3F)); o += (char)(0x80 | ((cp >> 6) & 0x3F)); o += (char)(0x80 | (cp & 0x3F)); }
  }
  std::string str() {
    i_++;  // "
    std::string o;
    for (;;) {
      if (i_ >= s_.size()) err("texto sin cerrar");
      unsigned char c = s_[i_++];
      if (c == '"') return o;
      if (c < 0x20) err("carácter de control sin escapar en un texto");
      if (c != '\\') { o += (char)c; continue; }
      if (i_ >= s_.size()) err("escape incompleto");
      char e = s_[i_++];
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
          unsigned cp = hex4();
          if (cp >= 0xD800 && cp <= 0xDBFF) {
            if (i_ + 1 < s_.size() && s_[i_] == '\\' && s_[i_ + 1] == 'u') {
              i_ += 2;
              unsigned lo = hex4();
              if (lo < 0xDC00 || lo > 0xDFFF) err("par sustituto inválido");
              cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
            } else err("par sustituto incompleto");
          } else if (cp >= 0xDC00 && cp <= 0xDFFF) err("par sustituto inválido");
          utf8(o, cp);
          break;
        }
        default: err("escape desconocido");
      }
    }
  }
};

}  // namespace detail

inline Json Json::parse(const std::string& text) { return detail::JsonParser(text).run(); }

}  // namespace dpx
