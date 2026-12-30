#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace pogue {

// Downloadable content and updates, which belong to a game that is elsewhere. What is said is JSON.
// list PATH [--game GAME], installed [TITLE_ID], install PATH [--game GAME] [--progress], remove TITLE_ID FILE
// Returns what the program ends with, and -1 for something it doesn't know
int Content(const std::vector<std::string>& args);

struct Package {
  std::filesystem::path path;
  std::string file;  // what a game knows it by
  uint32_t title_id;
  uint32_t type;
};
// Those at these paths that a game can use where they are: the others are named in the log
std::vector<Package> Packages(const std::vector<std::filesystem::path>& paths);

}  // namespace pogue
