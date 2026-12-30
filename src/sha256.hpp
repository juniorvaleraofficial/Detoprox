// Detoprox — SHA-256 (FIPS 180-4) sin dependencias. Se usa para guardar los tokens de usuario como hash.
#pragma once
#include <cstdint>
#include <cstring>
#include <string>

namespace dpx {

class Sha256 {
 public:
  Sha256() { reset(); }
  void reset() {
    static const uint32_t init[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    std::memcpy(h_, init, sizeof h_);
    len_ = 0;
    fill_ = 0;
  }
  void update(const void* data, size_t n) {
    const unsigned char* p = static_cast<const unsigned char*>(data);
    len_ += n;
    while (n > 0) {
      size_t take = 64 - fill_ < n ? 64 - fill_ : n;
      std::memcpy(buf_ + fill_, p, take);
      fill_ += take; p += take; n -= take;
      if (fill_ == 64) { block(buf_); fill_ = 0; }
    }
  }
  // Devuelve el resumen en bruto (32 bytes) y deja el objeto listo para reutilizar.
  std::string raw() {
    uint64_t bits = len_ * 8;
    unsigned char pad = 0x80;
    update(&pad, 1);
    unsigned char zero = 0;
    while (fill_ != 56) update(&zero, 1);
    unsigned char l[8];
    for (int i = 0; i < 8; i++) l[i] = (unsigned char)(bits >> (56 - 8 * i));
    update(l, 8);
    std::string out(32, '\0');
    for (int i = 0; i < 8; i++)
      for (int k = 0; k < 4; k++) out[4 * i + k] = (char)(h_[i] >> (24 - 8 * k));
    reset();
    return out;
  }
  // Lo mismo en hexadecimal (64 caracteres).
  std::string hex() {
    static const char* d = "0123456789abcdef";
    std::string r = raw(), out;
    for (unsigned char c : r) { out += d[c >> 4]; out += d[c & 0xF]; }
    return out;
  }

 private:
  uint32_t h_[8];
  unsigned char buf_[64];
  size_t fill_ = 0;
  uint64_t len_ = 0;
  static uint32_t rotr(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }
  void block(const unsigned char* p) {
    static const uint32_t K[64] = {
        0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be,
        0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa,
        0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967, 0x27b70a85,
        0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3,
        0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070, 0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f,
        0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
    uint32_t w[64];
    for (int i = 0; i < 16; i++)
      w[i] = ((uint32_t)p[4 * i] << 24) | ((uint32_t)p[4 * i + 1] << 16) | ((uint32_t)p[4 * i + 2] << 8) | (uint32_t)p[4 * i + 3];
    for (int i = 16; i < 64; i++) {
      uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
      uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
      w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    uint32_t a = h_[0], b = h_[1], c = h_[2], d = h_[3], e = h_[4], f = h_[5], g = h_[6], h = h_[7];
    for (int i = 0; i < 64; i++) {
      uint32_t S1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25), ch = (e & f) ^ (~e & g);
      uint32_t t1 = h + S1 + ch + K[i] + w[i];
      uint32_t S0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22), mj = (a & b) ^ (a & c) ^ (b & c);
      uint32_t t2 = S0 + mj;
      h = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
    }
    h_[0] += a; h_[1] += b; h_[2] += c; h_[3] += d; h_[4] += e; h_[5] += f; h_[6] += g; h_[7] += h;
  }
};

inline std::string toHex(const std::string& raw) {
  static const char* d = "0123456789abcdef";
  std::string out;
  for (unsigned char c : raw) { out += d[c >> 4]; out += d[c & 0xF]; }
  return out;
}

// HMAC-SHA256 (RFC 2104). Las claves de más de 64 bytes se resumen primero.
class HmacSha256 {
 public:
  explicit HmacSha256(const std::string& key) {
    std::string k = key;
    if (k.size() > 64) { Sha256 h; h.update(k.data(), k.size()); k = h.raw(); }
    k.resize(64, '\0');
    std::string ip(64, '\0'), op(64, '\0');
    for (size_t i = 0; i < 64; i++) { ip[i] = (char)(k[i] ^ 0x36); op[i] = (char)(k[i] ^ 0x5c); }
    inner_.update(ip.data(), 64);
    outer_.update(op.data(), 64);
  }
  std::string mac(const std::string& msg) const {
    Sha256 a = inner_;
    a.update(msg.data(), msg.size());
    std::string d = a.raw();
    Sha256 b = outer_;
    b.update(d.data(), d.size());
    return b.raw();
  }

 private:
  Sha256 inner_, outer_;
};

// PBKDF2-HMAC-SHA256 (RFC 8018). Devuelve `dkLen` bytes en bruto. Se usa para guardar contraseñas.
inline std::string pbkdf2Sha256(const std::string& password, const std::string& salt, unsigned iterations, size_t dkLen) {
  HmacSha256 h(password);
  std::string out;
  for (uint32_t block = 1; out.size() < dkLen; block++) {
    std::string s = salt;
    for (int i = 3; i >= 0; i--) s += (char)(block >> (8 * i));
    std::string u = h.mac(s), t = u;
    for (unsigned i = 1; i < iterations; i++) {
      u = h.mac(u);
      for (size_t j = 0; j < t.size(); j++) t[j] = (char)(t[j] ^ u[j]);
    }
    out += t;
  }
  out.resize(dkLen);
  return out;
}

inline std::string sha256Hex(const std::string& s) {
  Sha256 h;
  h.update(s.data(), s.size());
  return h.hex();
}

}  // namespace dpx
