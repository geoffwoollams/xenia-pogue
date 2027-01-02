// A crash in the emulator itself is written to the log and ends the program as ever; a fault the emulator claims isn't.
// usage: xenia-pogue-crash-test LOG null|abort|fpe|claimed|fiber. The first three crash
#include <signal.h>
#include <sys/mman.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "crash.h"
#include "xenia/base/exception_handler.h"

namespace {

void* watched;
bool on_a_fiber;

// As for memory that stands in for the console's hardware
bool Claim(xe::Exception* ex, void*) {
  if (ex->code() != xe::Exception::Code::kAccessViolation || ex->fault_address() != reinterpret_cast<uint64_t>(watched)) {
    return false;
  }
  // As for a crash on a fiber, of which the callers are written though it is claimed
  if (on_a_fiber) {
    pogue_log_callers();
  }
  mprotect(watched, size_t(sysconf(_SC_PAGESIZE)), PROT_READ | PROT_WRITE);
  return true;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) {
    return 2;
  }
  std::FILE* log = std::fopen(argv[1], "w");
  std::fputs("i> the run\n", log);
  std::fclose(log);
  pogue::crash::Install(argv[1]);
  xe::ExceptionHandler::Install(Claim, nullptr);
  watched = mmap(nullptr, size_t(sysconf(_SC_PAGESIZE)), PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
  on_a_fiber = !std::strcmp(argv[2], "fiber");
  *static_cast<volatile int*>(watched) = 1;
  if (!std::strcmp(argv[2], "claimed") || on_a_fiber) {
    return *static_cast<volatile int*>(watched) == 1 ? 0 : 1;
  }
  if (!std::strcmp(argv[2], "abort")) {
    std::abort();
  }
  if (!std::strcmp(argv[2], "fpe")) {
    volatile int zero = 0;
    return argc / zero;
  }
  volatile int* volatile nothing = nullptr;
  return *nothing;
}
