#include "watch.h"

#include <SDL3/SDL.h>
#include <semaphore.h>
#include <signal.h>
#include <unistd.h>

#include <cerrno>
#include <ctime>
#include <initializer_list>
#include <thread>

namespace pogue::watch {

namespace {

// From the wish to end until it is done by force, in seconds
constexpr time_t kPatience = 3;

// One for each thread: either may be the one that gets stuck
sem_t tell, end;

void Wanted() {
  sem_post(&end);
  sem_post(&tell);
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
  for (;;) {
    Wait(tell);
    SDL_Event event = {};
    event.type = SDL_EVENT_QUIT;
    SDL_PushEvent(&event);
  }
}

// Any lock may be held by a thread that is stuck, malloc's too: only what a signal handler may do
void End() {
  Wait(end);
  timespec left = {kPatience, 0};
  while (nanosleep(&left, &left) && errno == EINTR) {
  }
  static const char line[] = "the program doesn't answer, and is ended by force\n";
  [[maybe_unused]] const ssize_t written = write(STDERR_FILENO, line, sizeof line - 1);
  _exit(0);
}

}  // namespace

void Start() {
  sem_init(&tell, 0, 0);
  sem_init(&end, 0, 0);
  // Signals are for the other threads
  sigset_t all, before;
  sigfillset(&all);
  for (const int crash : {SIGSEGV, SIGBUS, SIGABRT, SIGFPE, SIGILL}) {
    sigdelset(&all, crash);
  }
  pthread_sigmask(SIG_SETMASK, &all, &before);
  std::thread(Tell).detach();
  std::thread(End).detach();
  pthread_sigmask(SIG_SETMASK, &before, nullptr);
  struct sigaction action = {};
  action.sa_handler = OnSignal;
  action.sa_flags = SA_RESTART;
  sigaction(SIGTERM, &action, nullptr);
  sigaction(SIGINT, &action, nullptr);
}

void Ending() { sem_post(&end); }

}  // namespace pogue::watch
