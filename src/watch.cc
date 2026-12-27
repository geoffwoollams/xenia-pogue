#include "watch.h"

#include <SDL3/SDL.h>
#include <dirent.h>
#include <fcntl.h>
#include <semaphore.h>
#include <signal.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <initializer_list>
#include <mutex>
#include <thread>

namespace pogue::watch {

namespace {

// In milliseconds. Pogue ends a runner by force after 15 seconds
constexpr uint64_t kForWindow = 2000;  // the window's thread gets this long to begin with the end
constexpr uint64_t kForWork = 3000;    // this long may pass with no sign of work
constexpr uint64_t kForTurns = 5000;   // and this long with no more than waiting for its turn on a busy computer
constexpr uint64_t kAtMost = 12000;
constexpr uint64_t kStuck = 1000;  // a picture that takes longer
constexpr uint64_t kLookEvery = 50;
constexpr uint64_t kThreadsEvery = 250;

Asks asks;
// One for each thread: either may be the one that gets stuck
sem_t tell, end;
std::atomic<bool> wanted{false};
std::atomic<uint32_t> steps{0};

// Held by the window's thread, but for when it is Away
std::mutex desktop;
std::atomic<uint64_t> away_since{0};  // 0: it isn't

static_assert(std::atomic<bool>::is_always_lock_free);

uint64_t Now() {
  timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  return uint64_t(now.tv_sec) * 1000 + uint64_t(now.tv_nsec) / 1'000'000;
}

void Sleep(uint64_t milliseconds) {
  timespec left = {time_t(milliseconds / 1000), long(milliseconds % 1000 * 1'000'000)};
  while (nanosleep(&left, &left) && errno == EINTR) {
  }
}

void Wanted() {
  if (!wanted.exchange(true)) {
    sem_post(&end);
    sem_post(&tell);
  }
}

void OnSignal(int) {
  const int error = errno;
  Wanted();
  errno = error;
}

void Wait(sem_t& semaphore) {
  while (sem_wait(&semaphore)) {
  }
}

void Tell() {
  Wait(tell);
  SDL_Event event = {};
  event.type = SDL_EVENT_QUIT;
  SDL_PushEvent(&event);
}

// Whether the threads get on without it being seen: any of them waits for a disk, or the window's for its turn on a busy
// computer. A thread that computes without an end waits for its turns too, so that counts for a second of its time only.
// Nothing here takes memory: any lock may be held by a thread that is stuck, malloc's too
class Threads {
 public:
  bool disk = false, turn = false;

  void Look() {
    disk = turn = false;
    // (opendir takes memory)
    const int folder = open("/proc/self/task", O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (folder < 0) {
      return;
    }
    alignas(dirent64) char entries[4096];
    for (ssize_t got; (got = getdents64(folder, entries, sizeof entries)) > 0;) {
      for (ssize_t at = 0; at < got;) {
        const auto* entry = reinterpret_cast<const dirent64*>(entries + at);
        at += entry->d_reclen;
        char path[64], text[512];
        const int id = std::atoi(entry->d_name);
        std::snprintf(path, sizeof path, "/proc/self/task/%d/stat", id);
        if (id <= 0 || !Read(path, text, sizeof text)) {
          continue;
        }
        const char* rest = std::strrchr(text, ')');
        disk |= rest && rest[1] == ' ' && rest[2] == 'D';
      }
    }
    close(folder);
    char text[128];
    unsigned long long ran = 0, waited = 0;
    std::snprintf(text, sizeof text, "/proc/self/task/%d/schedstat", int(getpid()));
    if (!Read(text, text, sizeof text) || std::sscanf(text, "%llu %llu", &ran, &waited) != 2) {
      return;
    }
    if (!looked_) {
      looked_ = true;
      first_ = ran;
    } else {
      turn = waited - waited_ >= kThreadsEvery * 1'000'000 / 8 && ran - first_ < 1'000'000'000;
    }
    waited_ = waited;
  }

 private:
  static bool Read(const char* path, char* text, size_t size) {
    const int file = open(path, O_RDONLY | O_CLOEXEC);
    if (file < 0) {
      return false;
    }
    const ssize_t got = read(file, text, size - 1);
    close(file);
    text[got > 0 ? got : 0] = 0;
    return got > 0;
  }

  bool looked_ = false;
  unsigned long long first_ = 0, waited_ = 0;
};

// Any lock may be held by a thread that is stuck, malloc's too: only what a signal handler may do
void End() {
  Wait(end);
  // When the window's thread should have begun, when something last got on, when it was last more than waiting for a turn
  uint64_t start = Now(), window_at = start, worked_at = start, step_at = start, threads_at = start, last = start;
  uint32_t step = 0;
  Threads threads;
  threads.Look();
  for (;;) {
    Sleep(kLookEvery);
    const uint64_t now = Now();
    // The whole process stood still, or its turn didn't come
    if (const uint64_t late = now - last; late > 4 * kLookEvery) {
      for (uint64_t* each : {&start, &window_at, &worked_at, &step_at, &threads_at}) {
        *each += late - kLookEvery;
      }
    }
    last = now;
    if (const uint32_t now_step = steps; now_step != step) {
      step = now_step;
      worked_at = step_at = now;
    }
    if (asks.writes && asks.writes()) {
      window_at = worked_at = step_at = now;
    }
    if (now - threads_at >= kThreadsEvery) {
      threads_at = now;
      threads.Look();
      if (threads.disk) {
        worked_at = step_at = now;
      }
      if (now - step_at < kForTurns && threads.turn) {
        window_at = worked_at = now;
      }
    }
    if ((!step && now - window_at >= kForWindow && !threads.disk) || now - worked_at >= kForWork || now - start >= kAtMost) {
      static const char line[] = "the program doesn't answer, and is ended by force\n";
      [[maybe_unused]] const ssize_t written = write(STDERR_FILENO, line, sizeof line - 1);
      _exit(0);
    }
  }
}

// A thread of its own too, as reading events can get stuck where the window's thread is
void WatchDesktop() {
  for (;;) {
    Sleep(2 * kLookEvery);
    const uint64_t since = away_since;
    if (!since || Now() - since < kStuck || wanted || !desktop.try_lock()) {
      continue;
    }
    // Still the same picture? The events stay where they are, for the window's thread if it comes back
    if (away_since == since) {
      SDL_PumpEvents();
      if (asks.wants_out(Now() - since)) {
        Wanted();
      }
    }
    desktop.unlock();
  }
}

}  // namespace

void Start(const Asks& given) {
  asks = given;
  sem_init(&tell, 0, 0);
  sem_init(&end, 0, 0);
  desktop.lock();
  // Signals are for the other threads
  sigset_t all, before;
  sigfillset(&all);
  for (const int crash : {SIGSEGV, SIGBUS, SIGABRT, SIGFPE, SIGILL}) {
    sigdelset(&all, crash);
  }
  pthread_sigmask(SIG_SETMASK, &all, &before);
  std::thread(Tell).detach();
  std::thread(End).detach();
  if (asks.wants_out) {
    std::thread(WatchDesktop).detach();
  }
  pthread_sigmask(SIG_SETMASK, &before, nullptr);
  struct sigaction action = {};
  action.sa_handler = OnSignal;
  action.sa_flags = SA_RESTART;
  for (const int number : {SIGTERM, SIGINT, SIGHUP}) {
    sigaction(number, &action, nullptr);
  }
}

void Ending() {
  ++steps;
  Wanted();
}

Away::Away() {
  away_since = Now();
  desktop.unlock();
}

Away::~Away() {
  desktop.lock();
  away_since = 0;
}

}  // namespace pogue::watch
