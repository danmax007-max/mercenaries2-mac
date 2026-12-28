// macOS / POSIX crash diagnostic logger (adapted from Magna Carta II / 360tools).
// Installs both POSIX signal handlers (for normal faults) and a ReXGlue fallback
// ExceptionHandler (so unhandled guest access violations log & exit instead of spinning).
#include <csignal>
#include <cstdio>
#include <cstring>
#include <execinfo.h>
#include <fcntl.h>
#include <unistd.h>

#include <rex/exception_handler.h>

namespace {

void WriteStr(int fd, const char* s) {
  if (fd >= 0 && s) {
    size_t len = std::strlen(s);
    while (len > 0) {
      ssize_t w = ::write(fd, s, len);
      if (w <= 0) break;
      s += w;
      len -= static_cast<size_t>(w);
    }
  }
}

void LogBacktrace(const char* header) {
  void* frames[48];
  int n = backtrace(frames, 48);

  int fd = ::open("crash_diag.log", O_WRONLY | O_CREAT | O_APPEND, 0644);
  if (fd >= 0) {
    WriteStr(fd, "\n");
    WriteStr(fd, header);
    WriteStr(fd, "\n");
    backtrace_symbols_fd(frames, n, fd);
    ::close(fd);
  }
  WriteStr(STDERR_FILENO, "\n");
  WriteStr(STDERR_FILENO, header);
  WriteStr(STDERR_FILENO, "\n");
  backtrace_symbols_fd(frames, n, STDERR_FILENO);
}

void CrashHandler(int sig, siginfo_t* info, void* /*ucontext*/) {
  char buf[128];
  std::snprintf(buf, sizeof(buf), "==== SIGNAL %d (addr=%p) ====", sig,
                info ? info->si_addr : nullptr);
  LogBacktrace(buf);
  std::signal(sig, SIG_DFL);
  std::raise(sig);
}

bool UnhandledRexException(rex::arch::Exception* ex, void* /*data*/) {
  char buf[160];
  std::snprintf(buf, sizeof(buf),
                "==== UNHANDLED REX EXCEPTION code=%d fault_addr=0x%llX pc=0x%llX ====",
                static_cast<int>(ex->code()),
                static_cast<unsigned long long>(ex->fault_address()),
                static_cast<unsigned long long>(ex->pc()));
  LogBacktrace(buf);
  ::_exit(1);
}

struct Install {
  Install() {
    struct sigaction sa {};
    sa.sa_sigaction = CrashHandler;
    sa.sa_flags = SA_SIGINFO | SA_RESETHAND;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGSEGV, &sa, nullptr);
    sigaction(SIGBUS, &sa, nullptr);
    sigaction(SIGABRT, &sa, nullptr);
  }
} g_install;

}  // namespace

namespace mercs2_diag {

void InstallFallbackExceptionHandler() {
  rex::arch::ExceptionHandler::Install(&UnhandledRexException, nullptr);
}

void UninstallFallbackExceptionHandler() {
  rex::arch::ExceptionHandler::Uninstall(&UnhandledRexException, nullptr);
}

}  // namespace mercs2_diag
