#pragma once

#include <string>
#include <vector>

namespace pogue {

// Downloadable content and updates, which belong to a game that is elsewhere. What is said is JSON.
// list PATH [--game GAME], installed [TITLE_ID], install PATH [--game GAME] [--progress], remove TITLE_ID FILE
// Returns what the program ends with, and -1 for something it doesn't know
int Content(const std::vector<std::string>& args);

}  // namespace pogue
