// Detoprox — capa de portabilidad POSIX / Windows (sockets, tiempo, entrada oculta de contraseñas).
#pragma once
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <iostream>
#include <string>

#if defined(__EMSCRIPTEN__)
  namespace dpx {
  inline void dpxGmtime(const std::time_t* t, std::tm* out) { gmtime_r(t, out); }
  inline void dpxLocaltime(const std::time_t* t, std::tm* out) { localtime_r(t, out); }
  }  // namespace dpx

#elif defined(_WIN32)
  #ifndef NOMINMAX
    #define NOMINMAX
  #endif
  #ifndef WIN32_LEAN_AND_MEAN
    #define WIN32_LEAN_AND_MEAN
  #endif
  #include <winsock2.h>
  #include <ws2tcpip.h>
  #include <windows.h>
  #include <io.h>
  #include <fcntl.h>

  namespace dpx {
  using dpx_sock_t = SOCKET;
  constexpr dpx_sock_t DPX_INVALID_SOCK = INVALID_SOCKET;
  constexpr int DPX_MSG_NOSIGNAL = 0;

  struct DpxWinsockInit {
    bool ok = false;
    DpxWinsockInit() {
      WSADATA wsa{};
      ok = (WSAStartup(MAKEWORD(2, 2), &wsa) == 0);
    }
    ~DpxWinsockInit() {
      if (ok) WSACleanup();
    }
  };
  inline DpxWinsockInit& dpxEnsureWinsock() {
    static DpxWinsockInit init;
    return init;
  }
  inline void dpxCloseSock(dpx_sock_t fd) { closesocket(fd); }
  inline void dpxShutdownWrite(dpx_sock_t fd) { shutdown(fd, SD_SEND); }
  inline int dpxPoll(WSAPOLLFD* fds, unsigned long nfds, int timeoutMs) { return WSAPoll(fds, nfds, timeoutMs); }
  inline void dpxSetSockTimeout(dpx_sock_t fd, int optname, int sec) {
    DWORD ms = (DWORD)(sec * 1000);
    setsockopt(fd, SOL_SOCKET, optname, reinterpret_cast<const char*>(&ms), sizeof(ms));
  }
  inline void dpxSleepMs(unsigned ms) { Sleep(ms); }
  inline std::string dpxLastSockErr() {
    int code = WSAGetLastError();
    return "WSA error " + std::to_string(code);
  }
  inline void dpxSetBinaryStdio() {
    _setmode(_fileno(stdin), _O_BINARY);
    _setmode(_fileno(stdout), _O_BINARY);
  }
  inline void dpxGmtime(const std::time_t* t, std::tm* out) { gmtime_s(out, t); }
  inline void dpxLocaltime(const std::time_t* t, std::tm* out) { localtime_s(out, t); }
  inline void dpxIgnoreSigpipe() {}
  inline void dpxEnableNoSigpipe(dpx_sock_t) {}
  inline int dpxSend(dpx_sock_t fd, const char* data, size_t len) {
    return ::send(fd, data, (int)len, 0);
  }
  inline int dpxRecv(dpx_sock_t fd, char* buf, size_t len) {
    return ::recv(fd, buf, (int)len, 0);
  }
  inline void dpxOpenBrowser(const std::string& url) {
    std::string cmd = "start \"\" \"" + url + "\"";
    if (std::system(cmd.c_str()) != 0) {}
  }

  // Lee una contraseña sin mostrarla. En consola la pide dos veces; en tubería lee la primera línea.
  inline bool dpxReadSecret(const std::string& prompt, std::string& out) {
    auto strip = [](std::string& v) { while (!v.empty() && (v.back() == '\r' || v.back() == '\n')) v.pop_back(); };
    HANDLE hIn = GetStdHandle(STD_INPUT_HANDLE);
    DWORD mode = 0;
    if (hIn == INVALID_HANDLE_VALUE || !GetConsoleMode(hIn, &mode)) {
      if (!std::getline(std::cin, out)) return false;
      strip(out);
      return true;
    }
    std::string again;
    bool ok = true;
    for (int pass = 0; pass < 2 && ok; pass++) {
      std::cerr << (pass == 0 ? prompt : "Repite la contraseña: ");
      SetConsoleMode(hIn, mode & ~ENABLE_ECHO_INPUT);
      ok = (bool)std::getline(std::cin, pass == 0 ? out : again);
      SetConsoleMode(hIn, mode);
      std::cerr << "\n";
    }
    strip(out); strip(again);
    if (ok && out != again) { std::cerr << "error: las contraseñas no coinciden.\n"; return false; }
    return ok;
  }
  }  // namespace dpx

#else
  #include <arpa/inet.h>
  #include <cerrno>
  #include <cstring>
  #include <netinet/in.h>
  #include <poll.h>
  #include <signal.h>
  #include <sys/socket.h>
  #include <termios.h>
  #include <unistd.h>

  namespace dpx {
  using dpx_sock_t = int;
  constexpr dpx_sock_t DPX_INVALID_SOCK = -1;
  #ifdef MSG_NOSIGNAL
  constexpr int DPX_MSG_NOSIGNAL = MSG_NOSIGNAL;
  #else
  constexpr int DPX_MSG_NOSIGNAL = 0;
  #endif

  struct DpxWinsockInit { bool ok = true; };
  inline DpxWinsockInit& dpxEnsureWinsock() { static DpxWinsockInit init; return init; }
  inline void dpxCloseSock(dpx_sock_t fd) { ::close(fd); }
  inline void dpxShutdownWrite(dpx_sock_t fd) { ::shutdown(fd, SHUT_WR); }
  inline int dpxPoll(pollfd* fds, nfds_t nfds, int timeoutMs) { return ::poll(fds, nfds, timeoutMs); }
  inline void dpxSetSockTimeout(dpx_sock_t fd, int optname, int sec) {
    timeval tv{sec, 0};
    setsockopt(fd, SOL_SOCKET, optname, &tv, sizeof(tv));
  }
  inline void dpxSleepMs(unsigned ms) { ::usleep(ms * 1000u); }
  inline std::string dpxLastSockErr() { return std::strerror(errno); }
  inline void dpxSetBinaryStdio() {}
  inline void dpxGmtime(const std::time_t* t, std::tm* out) { gmtime_r(t, out); }
  inline void dpxLocaltime(const std::time_t* t, std::tm* out) { localtime_r(t, out); }
  inline void dpxIgnoreSigpipe() { ::signal(SIGPIPE, SIG_IGN); }
  inline void dpxEnableNoSigpipe(dpx_sock_t fd) {
    #ifdef SO_NOSIGPIPE
    int one = 1;
    setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof(one));
    #else
    (void)fd;
    #endif
  }
  inline ssize_t dpxSend(dpx_sock_t fd, const char* data, size_t len) {
    return ::send(fd, data, len, DPX_MSG_NOSIGNAL);
  }
  inline ssize_t dpxRecv(dpx_sock_t fd, char* buf, size_t len) {
    return ::recv(fd, buf, len, 0);
  }
  inline void dpxOpenBrowser(const std::string& url) {
    #ifdef __APPLE__
    std::string cmd = "open '" + url + "' >/dev/null 2>&1 &";
    #else
    std::string cmd = "xdg-open '" + url + "' >/dev/null 2>&1 &";
    #endif
    if (std::system(cmd.c_str()) != 0) {}
  }

  // Lee una contraseña sin mostrarla. En una terminal la pide dos veces; sin terminal toma la primera línea.
  inline bool dpxReadSecret(const std::string& prompt, std::string& out) {
    auto strip = [](std::string& v) { while (!v.empty() && (v.back() == '\r' || v.back() == '\n')) v.pop_back(); };
    if (!isatty(STDIN_FILENO)) {
      if (!std::getline(std::cin, out)) return false;
      strip(out);
      return true;
    }
    termios old{}, quiet{};
    tcgetattr(STDIN_FILENO, &old);
    quiet = old;
    quiet.c_lflag &= ~(tcflag_t)ECHO;
    std::string again;
    bool ok = true;
    for (int pass = 0; pass < 2 && ok; pass++) {
      std::cerr << (pass == 0 ? prompt : "Repite la contraseña: ");
      tcsetattr(STDIN_FILENO, TCSANOW, &quiet);
      ok = (bool)std::getline(std::cin, pass == 0 ? out : again);
      tcsetattr(STDIN_FILENO, TCSANOW, &old);
      std::cerr << "\n";
    }
    strip(out); strip(again);
    if (ok && out != again) { std::cerr << "error: las contraseñas no coinciden.\n"; return false; }
    return ok;
  }
  }  // namespace dpx
#endif
