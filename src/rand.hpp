// Detoprox — bytes aleatorios criptográficos (BCryptGenRandom en Windows, /dev/urandom en POSIX).
#pragma once
#include <string>
#include <vector>

#ifdef _WIN32
  #ifndef NOMINMAX
    #define NOMINMAX
  #endif
  #ifndef WIN32_LEAN_AND_MEAN
    #define WIN32_LEAN_AND_MEAN
  #endif
  #include <windows.h>
  #include <bcrypt.h>
#else
  #include <fstream>
#endif

namespace dpx {

// `nbytes` bytes aleatorios en hexadecimal (2·nbytes caracteres). false si no se pudo leer la fuente del sistema.
inline bool randomHex(size_t nbytes, std::string& out) {
  static const char* d = "0123456789abcdef";
  std::vector<unsigned char> buf(nbytes);
#ifdef _WIN32
  if (nbytes > 0 && BCryptGenRandom(nullptr, buf.data(), (ULONG)nbytes, BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0)
    return false;
#else
  std::ifstream r("/dev/urandom", std::ios::binary);
  if (!r) return false;
  if (nbytes > 0 && !r.read(reinterpret_cast<char*>(buf.data()), (std::streamsize)nbytes))
    return false;
#endif
  out.clear();
  out.reserve(nbytes * 2);
  for (unsigned char c : buf) {
    out += d[c >> 4];
    out += d[c & 0xF];
  }
  return true;
}

}  // namespace dpx
