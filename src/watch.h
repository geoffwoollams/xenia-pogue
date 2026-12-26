#pragma once

// Ends the program even if one of its threads never comes back, as from a graphics card or a desktop that no longer answers.
namespace pogue::watch {

// Before SDL's video is started, which otherwise takes SIGTERM and SIGINT for itself. They become SDL_EVENT_QUIT
void Start();
// The program is ending by itself, and has as long for it as after a signal
void Ending();

}  // namespace pogue::watch
