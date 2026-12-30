// Detoprox — formateador canónico de archivos .dpx (`dpx fmt` y LSP formatting).
#pragma once
#include <cmath>
#include <cstdio>
#include <sstream>
#include <string>
#include <vector>

#include "dtp.hpp"
#include "json.hpp"

namespace dpx {

namespace detail {
inline bool isPlainIdent(const std::string& s) {
  if (s.empty()) return false;
  unsigned char c0 = (unsigned char)s[0];
  if (!(std::isalpha(c0) || c0 == '_')) return false;
  for (unsigned char c : s) if (!(std::isalnum(c) || c == '_')) return false;
  static const char* avoid[] = {"message", "per", "ignoring", "on", "set", "require", "own", "owner", "flow", "access", "unique", "no_overlap", "max_count", "max_sum", "check"};
  for (auto* k : avoid) if (s == k) return false;
  return true;
}
inline std::string fmtState(const std::string& s) {
  return isPlainIdent(s) ? s : Json::str(s).dump();
}
inline std::string fmtNum(double n) {
  if (std::isfinite(n) && n == std::floor(n) && std::fabs(n) < 1e15) {
    char buf[40];
    std::snprintf(buf, sizeof buf, "%lld", (long long)n);
    return buf;
  }
  char buf[40];
  std::snprintf(buf, sizeof buf, "%.15g", n);
  return buf;
}
inline std::string fmtType(const Field& f) {
  switch (f.type) {
    case Type::Int: return "int";
    case Type::Text: return "text";
    case Type::Decimal: return "decimal";
    case Type::Bool: return "bool";
    case Type::Date: return "date";
    case Type::DateTime: return "datetime";
    case Type::Ref: return "ref " + f.refModel;
    case Type::Enum: {
      std::string s = "enum(";
      for (size_t i = 0; i < f.enumValues.size(); i++) {
        if (i) s += ", ";
        s += Json::str(f.enumValues[i]).dump();
      }
      return s + ")";
    }
  }
  return "text";
}
inline std::string leadingComments(const std::string& src) {
  if (src.empty()) return "";
  std::istringstream in(src);
  std::string line, out;
  bool seenComment = false;
  while (std::getline(in, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    size_t a = line.find_first_not_of(" \t");
    if (a == std::string::npos) {
      if (seenComment) out += "\n";
      continue;
    }
    if (line[a] == '#' || (line[a] == '/' && a + 1 < line.size() && line[a + 1] == '/')) {
      seenComment = true;
      out += line.substr(a) + "\n";
      continue;
    }
    break;
  }
  while (!out.empty() && out.size() >= 2 && out[out.size() - 1] == '\n' && out[out.size() - 2] == '\n') out.pop_back();
  return out;
}
}  // namespace detail

inline std::string formatDpx(const App& app, const std::string& originalSrc = "") {
  std::ostringstream o;
  std::string hdr = detail::leadingComments(originalSrc);
  if (!hdr.empty()) o << hdr << "\n";
  o << "app " << app.name << "\n";
  o << "db " << Json::str(app.db).dump() << "\n";
  if (!app.roles.empty()) {
    o << "\nroles ";
    for (size_t i = 0; i < app.roles.size(); i++) {
      if (i) o << ", ";
      o << app.roles[i];
    }
    o << "\n";
  }

  for (auto& m : app.models) {
    o << "\nmodel " << m.name << " {\n";
    size_t maxName = 0;
    for (auto& f : m.fields) if (f.name.size() > maxName) maxName = f.name.size();

    std::vector<bool> emittedCheck(m.checks.size(), false);
    for (auto& f : m.fields) {
      o << "  " << f.name << ":" << std::string(maxName + 1 - f.name.size(), ' ') << detail::fmtType(f);
      if (f.computed) {
        o << " = " << f.exprSrc << "\n";
        continue;
      }
      if (f.required) o << " required";
      if (f.unique) o << " unique";
      if (f.owner) o << " owner";
      if (f.onDelete != OnDelete::Restrict) o << " on_delete " << onDeleteName(f.onDelete);
      if (f.defval) {
        o << " default ";
        if (f.type == Type::Text || f.type == Type::Date || f.type == Type::DateTime || f.type == Type::Enum)
          o << Json::str(*f.defval).dump();
        else
          o << *f.defval;
      }
      if (f.min) o << " min(" << detail::fmtNum(*f.min) << ")";
      if (f.max) o << " max(" << detail::fmtNum(*f.max) << ")";
      if (f.minlen) o << " minlen(" << *f.minlen << ")";
      if (f.maxlen) o << " maxlen(" << *f.maxlen << ")";
      for (size_t ci = 0; ci < m.checks.size(); ci++) {
        if (!emittedCheck[ci] && m.checks[ci].field == f.name) {
          emittedCheck[ci] = true;
          o << " check " << m.checks[ci].src;
          if (!m.checks[ci].message.empty()) o << " message " << Json::str(m.checks[ci].message).dump();
        }
      }
      o << "\n";
    }

    for (auto& fl : m.flows) {
      o << "\n  flow " << fl.field << " {\n";
      for (auto& st : fl.order) {
        const auto* dst = fl.from(st);
        if (!dst || dst->empty()) continue;
        o << "    " << detail::fmtState(st) << " -> ";
        for (size_t i = 0; i < dst->size(); i++) {
          if (i) o << ", ";
          o << detail::fmtState((*dst)[i]);
        }
        o << "\n";
      }
      for (auto& a : fl.actions) {
        o << "    on " << detail::fmtState(a.state) << " set " << a.target << " = " << a.src << "\n";
      }
      for (auto& g : fl.guards) {
        o << "    on ";
        if (!g.from.empty()) o << detail::fmtState(g.from) << " -> ";
        o << detail::fmtState(g.state) << " require " << g.src;
        if (!g.message.empty()) o << " message " << Json::str(g.message).dump();
        o << "\n";
      }
      o << "  }\n";
    }

    bool anyRule = false;
    for (auto& u : m.uniques) {
      if (!anyRule) { o << "\n"; anyRule = true; }
      o << "  unique (";
      for (size_t i = 0; i < u.fields.size(); i++) { if (i) o << ", "; o << u.fields[i]; }
      o << ")\n";
    }
    for (auto& ov : m.overlaps) {
      if (!anyRule) { o << "\n"; anyRule = true; }
      o << "  no_overlap " << ov.start << ", " << ov.end;
      if (!ov.per.empty()) {
        o << " per ";
        for (size_t i = 0; i < ov.per.size(); i++) { if (i) o << ", "; o << ov.per[i]; }
      }
      if (!ov.ignoreField.empty()) {
        o << " ignoring " << ov.ignoreField;
        for (size_t i = 0; i < ov.ignoreValues.size(); i++) {
          o << (i ? ", " : " ") << detail::fmtState(ov.ignoreValues[i]);
        }
      }
      if (!ov.message.empty()) o << " message " << Json::str(ov.message).dump();
      o << "\n";
    }
    for (auto& mr : m.maxRules) {
      if (!anyRule) { o << "\n"; anyRule = true; }
      if (mr.isSum) o << "  max_sum " << mr.field << ", " << detail::fmtNum(mr.maxSum);
      else o << "  max_count " << mr.maxCount;
      if (!mr.per.empty()) {
        o << " per ";
        for (size_t i = 0; i < mr.per.size(); i++) { if (i) o << ", "; o << mr.per[i]; }
      }
      if (!mr.ignoreField.empty()) {
        o << " ignoring " << mr.ignoreField;
        for (size_t i = 0; i < mr.ignoreValues.size(); i++) {
          o << (i ? ", " : " ") << detail::fmtState(mr.ignoreValues[i]);
        }
      }
      if (!mr.message.empty()) o << " message " << Json::str(mr.message).dump();
      o << "\n";
    }
    for (size_t ci = 0; ci < m.checks.size(); ci++) {
      if (emittedCheck[ci]) continue;
      if (!anyRule) { o << "\n"; anyRule = true; }
      o << "  check " << m.checks[ci].src;
      if (!m.checks[ci].message.empty()) o << " message " << Json::str(m.checks[ci].message).dump();
      o << "\n";
    }

    if (m.access.declared) {
      o << "\n  access {\n";
      for (const char* act : {"read", "create", "update", "delete"}) {
        auto it = m.access.actions.find(act);
        if (it != m.access.actions.end()) {
          std::string a = act;
          o << "    " << a << std::string(7 - a.size(), ' ');
          for (size_t i = 0; i < it->second.size(); i++) { if (i) o << ", "; o << it->second[i].name; }
          o << "\n";
        }
        auto oit = m.access.ownActions.find(act);
        if (oit != m.access.ownActions.end()) {
          std::string a = act;
          o << "    " << a << std::string(7 - a.size(), ' ') << "own ";
          for (size_t i = 0; i < oit->second.size(); i++) { if (i) o << ", "; o << oit->second[i].name; }
          o << "\n";
        }
      }
      for (auto& kv : m.access.enter) {
        o << "    enter " << detail::fmtState(kv.first) << " ";
        for (size_t i = 0; i < kv.second.size(); i++) { if (i) o << ", "; o << kv.second[i].name; }
        o << "\n";
      }
      o << "  }\n";
    }
    o << "}\n";
  }
  return o.str();
}

}  // namespace dpx
