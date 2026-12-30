// The global lock belongs to the thread that a fiber runs on when it takes it, also when the fiber took it on another thread
// before. The lock's code is in this file too, so that the compiler sees both at once, as it does in a release.
#include "xenia/base/mutex.cc"

#include <ucontext.h>

#include <cstdio>
#include <thread>

namespace {
xe::xe_global_mutex lock;
ucontext_t fiber, host;
alignas(16) char stack[256 * 1024];

void Fiber() {
  lock.lock();
  lock.unlock();
  swapcontext(&fiber, &host);
  lock.lock();
  swapcontext(&fiber, &host);
}

void Run() { swapcontext(&host, &fiber); }
}  // namespace

int main() {
  getcontext(&fiber);
  fiber.uc_stack.ss_sp = stack;
  fiber.uc_stack.ss_size = sizeof(stack);
  makecontext(&fiber, Fiber, 0);
  Run();
  bool held = false, taken = true;
  std::thread other([&] {
    Run();
    held = lock.is_held_by_current_thread();
    std::thread([&] { taken = lock.try_lock(); }).join();
  });
  other.join();
  // (this is the thread that the fiber was on first)
  const bool inherited = lock.is_held_by_current_thread();
  if (!held || taken || inherited) {
    fprintf(stderr, "the lock is %sthe thread's that took it, %s another, and %sthe one's from before\n",
            held ? "" : "not ", taken ? "free for" : "not free for", inherited ? "" : "not ");
    return 1;
  }
  return 0;
}
