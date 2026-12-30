// Detoprox — servidor HTTP/1.1 (POSIX): hilos, límites, timeouts, lectura completa del cuerpo.
#pragma once
#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <signal.h>
#include <sys/socket.h>
#include <unistd.h>

#include <atomic>
#include <cctype>
#include <cstring>
#include <functional>
#include <map>
#include <string>
#include <thread>
#include <vector>

namespace dpx {

struct Request {
  std::string method, target, path;
  std::map<std::string, std::string> query, headers;
  std::string body;
  std::string peer;  // IP del cliente (para límites de intentos)
};

struct Response {
  int status = 200;
  std::string ctype = "application/json; charset=utf-8";
  std::string body;
  std::vector<std::pair<std::string, std::string>> headers;
};

using Handler = std::function<Response(const Request&)>;

inline std::string urlDecode(const std::string& s) {
  std::string o;
  for (size_t i = 0; i < s.size(); i++) {
    if (s[i] == '+') o += ' ';
    else if (s[i] == '%' && i + 2 < s.size() && std::isxdigit((unsigned char)s[i + 1]) && std::isxdigit((unsigned char)s[i + 2])) {
      o += (char)std::strtol(s.substr(i + 1, 2).c_str(), nullptr, 16);
      i += 2;
    } else o += s[i];
  }
  return o;
}

inline const char* statusText(int c) {
  switch (c) {
    case 200: return "OK"; case 201: return "Created"; case 204: return "No Content";
    case 400: return "Bad Request"; case 404: return "Not Found"; case 405: return "Method Not Allowed";
    case 408: return "Request Timeout"; case 409: return "Conflict"; case 411: return "Length Required";
    case 413: return "Payload Too Large"; case 422: return "Unprocessable Entity"; case 431: return "Request Header Fields Too Large";
    case 500: return "Internal Server Error"; case 501: return "Not Implemented"; case 503: return "Service Unavailable";
    default: return "OK";
  }
}

class HttpServer {
 public:
  size_t maxBody = 1 << 20;     // 1 MiB
  size_t maxHeader = 16 << 10;  // 16 KiB
  int maxConnections = 128;
  int timeoutSec = 10;
  std::string corsOrigin = "*";

  explicit HttpServer(Handler h) : handler_(std::move(h)) {}

  bool listen(const std::string& host, int port, std::string& err) {
    signal(SIGPIPE, SIG_IGN);
    fd_ = socket(AF_INET, SOCK_STREAM, 0);
    if (fd_ < 0) { err = std::strerror(errno); return false; }
    int one = 1;
    setsockopt(fd_, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons((uint16_t)port);
    if (inet_pton(AF_INET, host.c_str(), &a.sin_addr) != 1) { err = "dirección inválida '" + host + "'"; return false; }
    if (bind(fd_, (sockaddr*)&a, sizeof a) < 0) { err = std::string("no se pudo usar el puerto ") + std::to_string(port) + ": " + std::strerror(errno); return false; }
    if (::listen(fd_, 128) < 0) { err = std::strerror(errno); return false; }
    return true;
  }

  // Bloquea hasta que stop() sea llamado.
  void run() {
    while (!stop_) {
      pollfd p{fd_, POLLIN, 0};
      if (poll(&p, 1, 250) <= 0) continue;
      sockaddr_in pa{};
      socklen_t pl = sizeof pa;
      int c = accept(fd_, (sockaddr*)&pa, &pl);
      if (c < 0) continue;
      if (active_ >= maxConnections) { send503(c); close(c); continue; }
      active_++;
      char ip[INET_ADDRSTRLEN] = "?";
      inet_ntop(AF_INET, &pa.sin_addr, ip, sizeof ip);
      std::string peer = ip;
      std::thread([this, c, peer] { serve(c, peer); lingerClose(c); active_--; }).detach();
    }
    close(fd_);
    for (int i = 0; i < 40 && active_ > 0; i++) usleep(50000);
  }
  void stop() { stop_ = true; }

 private:
  Handler handler_;
  int fd_ = -1;
  std::atomic<bool> stop_{false};
  std::atomic<int> active_{0};

  // Cierre ordenado: avisa fin de escritura y descarta lo que el cliente aún envíe (evita RST antes de que lea el 413/400).
  static void lingerClose(int fd) {
    shutdown(fd, SHUT_WR);
    timeval tv{1, 0};
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    char tmp[8192];
    size_t drained = 0;
    while (drained < (8u << 20)) {
      ssize_t n = recv(fd, tmp, sizeof tmp, 0);
      if (n <= 0) break;
      drained += (size_t)n;
    }
    close(fd);
  }

  static void sendAll(int fd, const std::string& d) {
    size_t off = 0;
    while (off < d.size()) {
      ssize_t n = send(fd, d.data() + off, d.size() - off, MSG_NOSIGNAL);
      if (n <= 0) return;
      off += (size_t)n;
    }
  }
  void send503(int fd) { Response r; r.status = 503; r.ctype = "text/plain"; r.body = "busy"; write(fd, r); }

  void write(int fd, const Response& r) {
    std::string h = "HTTP/1.1 " + std::to_string(r.status) + " " + statusText(r.status) + "\r\n";
    h += "Content-Type: " + r.ctype + "\r\nContent-Length: " + std::to_string(r.body.size()) + "\r\nConnection: close\r\n";
    h += "X-Content-Type-Options: nosniff\r\n";
    if (!corsOrigin.empty()) {
      h += "Access-Control-Allow-Origin: " + corsOrigin + "\r\nAccess-Control-Allow-Methods: GET, POST, PUT, DELETE, OPTIONS\r\nAccess-Control-Allow-Headers: Content-Type, Authorization\r\n";
    }
    for (auto& kv : r.headers) h += kv.first + ": " + kv.second + "\r\n";
    h += "\r\n";
    sendAll(fd, h);
    if (!r.body.empty()) sendAll(fd, r.body);
  }

  static Response err(int code, const std::string& m) {
    Response r;
    r.status = code;
    r.body = "{\"error\":{\"code\":\"http_" + std::to_string(code) + "\",\"message\":\"" + m + "\"}}";
    return r;
  }

  void serve(int fd, const std::string& peer) {
    timeval tv{timeoutSec, 0};
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);

    std::string buf;
    char tmp[4096];
    size_t hend = std::string::npos;
    while (hend == std::string::npos) {
      if (buf.size() > maxHeader) { write(fd, err(431, "cabeceras demasiado grandes")); return; }
      ssize_t n = recv(fd, tmp, sizeof tmp, 0);
      if (n == 0) return;
      if (n < 0) { if (!buf.empty()) write(fd, err(408, "tiempo de espera agotado")); return; }
      buf.append(tmp, (size_t)n);
      hend = buf.find("\r\n\r\n");
    }
    if (hend > maxHeader) { write(fd, err(431, "cabeceras demasiado grandes")); return; }
    Request rq;
    rq.peer = peer;
    if (!parseHead(buf.substr(0, hend), rq)) { write(fd, err(400, "petición mal formada")); return; }
    if (rq.headers.count("transfer-encoding")) { write(fd, err(501, "Transfer-Encoding no soportado; usa Content-Length")); return; }

    size_t clen = 0;
    auto it = rq.headers.find("content-length");
    if (it != rq.headers.end()) {
      char* e = nullptr;
      unsigned long long v = std::strtoull(it->second.c_str(), &e, 10);
      if (it->second.empty() || *e != '\0') { write(fd, err(400, "Content-Length inválido")); return; }
      if (v > maxBody) { write(fd, err(413, "cuerpo demasiado grande")); return; }
      clen = (size_t)v;
    }
    if (clen > 0) {
      auto ex = rq.headers.find("expect");
      if (ex != rq.headers.end()) sendAll(fd, "HTTP/1.1 100 Continue\r\n\r\n");
    }
    rq.body = buf.substr(hend + 4);
    while (rq.body.size() < clen) {
      ssize_t n = recv(fd, tmp, sizeof tmp, 0);
      if (n <= 0) { write(fd, err(408, "cuerpo incompleto")); return; }
      rq.body.append(tmp, (size_t)n);
    }
    rq.body.resize(clen);

    Response r;
    try { r = handler_(rq); }
    catch (const std::exception& e) { fprintf(stderr, "[error] %s %s: %s\n", rq.method.c_str(), rq.target.c_str(), e.what()); r = err(500, "error interno"); }
    write(fd, r);
  }

  static bool parseHead(const std::string& head, Request& rq) {
    size_t le = head.find("\r\n");
    std::string line = head.substr(0, le);
    size_t s1 = line.find(' '), s2 = line.rfind(' ');
    if (s1 == std::string::npos || s2 == s1) return false;
    rq.method = line.substr(0, s1);
    rq.target = line.substr(s1 + 1, s2 - s1 - 1);
    if (line.compare(s2 + 1, 5, "HTTP/") != 0 || rq.target.empty() || rq.target[0] != '/') return false;
    size_t qm = rq.target.find('?');
    rq.path = rq.target.substr(0, qm);
    if (qm != std::string::npos) {
      std::string qs = rq.target.substr(qm + 1);
      size_t i = 0;
      while (i <= qs.size()) {
        size_t e = qs.find('&', i);
        if (e == std::string::npos) e = qs.size();
        std::string kv = qs.substr(i, e - i);
        if (!kv.empty()) {
          size_t eq = kv.find('=');
          std::string k = urlDecode(kv.substr(0, eq));
          std::string v = eq == std::string::npos ? "" : urlDecode(kv.substr(eq + 1));
          if (!rq.query.count(k)) rq.query[k] = v;
        }
        i = e + 1;
      }
    }
    size_t pos = le == std::string::npos ? head.size() : le + 2;
    while (pos < head.size()) {
      size_t e = head.find("\r\n", pos);
      if (e == std::string::npos) e = head.size();
      std::string h = head.substr(pos, e - pos);
      size_t c = h.find(':');
      if (c != std::string::npos) {
        std::string k = h.substr(0, c), v = h.substr(c + 1);
        for (auto& ch : k) ch = (char)std::tolower((unsigned char)ch);
        size_t a = v.find_first_not_of(" \t"), b = v.find_last_not_of(" \t");
        rq.headers[k] = a == std::string::npos ? "" : v.substr(a, b - a + 1);
      }
      pos = e + 2;
    }
    return true;
  }
};

}  // namespace dpx
