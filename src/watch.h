#pragma once

#include <cstdint>

// Ends the program even if one of its threads never comes back, as from a graphics card or a desktop that no longer answers. What
// takes long because a game is saving, or because the computer is busy, isn't cut off.
namespace pogue::watch {

struct Asks {
  // Whether something is being written that would be lost
  bool (*writes)() = nullptr;
  // Whether the player wants out, by the window's events, which nobody has dealt with for so many milliseconds
  bool (*wants_out)(uint64_t stuck) = nullptr;
};

// By the window's thread, before SDL's video is started, which otherwise takes SIGTERM and SIGINT for itself. They and SIGHUP
// become SDL_EVENT_QUIT
void Start(const Asks& asks = {});
// By the window's thread, when it is at the end, and after each step of that
void Ending();

// While one of these lives, the window's thread uses neither SDL's window nor its events. When that takes longer than a second,
// they are looked at in its place
struct Away {
  Away();
  ~Away();
  Away(const Away&) = delete;
  Away& operator=(const Away&) = delete;
};

}  // namespace pogue::watch
