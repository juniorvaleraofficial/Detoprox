// Detoprox — bytes aleatorios criptográficos desde /dev/urandom (Linux/macOS).
#pragma once
#include <fstream>
#include <string>

namespace dpx {

// `nbytes` bytes aleatorios en hexadecimal (2·nbytes caracteres). false si no se pudo leer la fuente del sistema.
inline bool randomHex(size_t nbytes, std::string& out) {
  std::ifstream r("/dev/urandom", std::ios::binary);
  if (!r) return false;
  static const char* d = "0123456789abcdef";
  out.clear();
  for (size_t i = 0; i < nbytes; i++) {
    unsigned char c;
    if (!r.read((char*)&c, 1)) return false;
    out += d[c >> 4];
    out += d[c & 0xF];
  }
  return true;
}

}  // namespace dpx
