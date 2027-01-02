#include "crash.h"

#include <dlfcn.h>
#include <execinfo.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/syscall.h>
#include <ucontext.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <ctime>

namespace pogue::crash {

namespace {

// In seconds: a handler that gets stuck ends the program too
constexpr unsigned kAtMost = 5;

int file = -1;
std::atomic<pid_t> crashing{0};
static_assert(std::atomic<pid_t>::is_always_lock_free);

// Nothing here takes memory or a lock of the program's own: either may be what broke
void Write(int to, const char* text, size_t length) {
  [[maybe_unused]] const ssize_t written = write(to, text, length);
}

// A place in the program as a file and how far into it, which is the same on every run
void WriteWhere(const char* before, const void* address) {
  Dl_info where{};
  const bool known = dladdr(address, &where) && where.dli_fname;
  const char* name = known ? std::strrchr(where.dli_fname, '/') : nullptr;
  char line[240];
  const int length = std::snprintf(line, sizeof line, "%s%.60s+%#zx %.90s\n", before,
                                   name ? name + 1 : known ? where.dli_fname : "?",
                                   size_t(static_cast<const char*>(address) - static_cast<const char*>(known ? where.dli_fbase : nullptr)),
                                   known && where.dli_sname ? where.dli_sname : "");
  Write(file, line, std::min(size_t(std::max(length, 0)), sizeof line - 1));
}

// The emulator writes its log on a thread of its own, which gets this long to finish the lines before the crash
void LetLogFinish() {
  timespec left = {0, 50'000'000};
  nanosleep(&left, nullptr);
}

void WriteCallers() {
  void* callers[40];
  const int count = backtrace(callers, int(std::size(callers)));
  for (int i = 0; i < count; ++i) {
    WriteWhere("  ", callers[i]);
  }
}

const char* Name(int number) {
  switch (number) {
    case SIGSEGV:
      return "SIGSEGV";
    case SIGBUS:
      return "SIGBUS";
    case SIGILL:
      return "SIGILL";
    case SIGFPE:
      return "SIGFPE";
    default:
      return "SIGABRT";
  }
}

// Ends the program as it would have ended without this
void Crashed(int number, siginfo_t* info, void* context) {
  const pid_t thread = pid_t(syscall(SYS_gettid));
  pid_t first = 0;
  if (!crashing.compare_exchange_strong(first, thread) && first != thread) {
    // Another one is writing, and ends the program when it is done
    for (;;) {
      pause();
    }
  }
  // (not again, if this one crashed while writing)
  if (first != thread) {
    alarm(kAtMost);
    LetLogFinish();
    const mcontext_t& at = static_cast<ucontext_t*>(context)->uc_mcontext;
#ifdef __aarch64__
    const auto pc = static_cast<uintptr_t>(at.pc);
#else
    const auto pc = static_cast<uintptr_t>(at.gregs[REG_RIP]);
#endif
    // (a signal that was sent has no address of a fault)
    const void* address = info->si_code > 0 ? info->si_addr : nullptr;
    char line[160];
    const int length = std::snprintf(line, sizeof line, "x> crashed: signal %d (%s) at %#llx, for the address %#llx\n", number,
                                     Name(number), static_cast<unsigned long long>(pc),
                                     static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(address)));
    Write(file, line, size_t(length));
    WriteWhere("x> in ", reinterpret_cast<const void*>(pc));
    WriteCallers();
    static const char said[] = "xenia-pogue: the game crashed\n";
    Write(STDERR_FILENO, said, sizeof said - 1);
  }
  signal(number, SIG_DFL);
  // A fault happens again on returning; what was raised or sent has to be raised again
  if (number == SIGABRT || info->si_code <= 0) {
    raise(number);
  }
}

}  // namespace

void Install(const std::filesystem::path& log) {
  // At the end of what is there, whatever else writes to it
  file = open(log.c_str(), O_WRONLY | O_APPEND | O_CREAT | O_CLOEXEC, 0666);
  if (file < 0) {
    file = STDERR_FILENO;
  }
  // The first call loads a library, which a signal handler mustn't
  void* first;
  backtrace(&first, 1);
  struct sigaction action = {};
  action.sa_sigaction = Crashed;
  action.sa_flags = SA_SIGINFO | SA_ONSTACK | SA_NODEFER;
  for (const int number : {SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT}) {
    sigaction(number, &action, nullptr);
  }
}

}  // namespace pogue::crash

extern "C" void pogue_log_callers() {
  using namespace pogue::crash;
  if (file < 0) {
    return;
  }
  LetLogFinish();
  static const char line[] = "x> the callers at the host crash on a fiber thread:\n";
  Write(file, line, sizeof line - 1);
  WriteCallers();
}
