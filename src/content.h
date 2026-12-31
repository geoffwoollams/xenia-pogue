#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace xe::vfs {
class Device;
class Entry;
}  // namespace xe::vfs

namespace pogue {

// Downloadable content and updates, which belong to a game that is elsewhere. What is said is JSON.
// list PATH [--discs] [--game GAME], installed [TITLE_ID], install PATH [--game GAME] [--progress], remove TITLE_ID FILE
// Returns what the program ends with, and -1 for something it doesn't know
int Content(const std::vector<std::string>& args);

struct Package {
  std::filesystem::path path;
  std::string file;  // what a game knows it by
  uint32_t title_id;
  uint32_t type;
  // Of one on a disc, whose image |path| is: where it is there
  std::shared_ptr<xe::vfs::Device> disc;
  xe::vfs::Entry* entry;
};
// Those at these paths that a game can use where they are: the others are named in the log
std::vector<Package> Packages(const std::vector<std::filesystem::path>& paths);

// How many packages of downloadable content for this game there are on a disc
size_t ExtrasOnDisc(const std::filesystem::path& disc, uint32_t title_id);

}  // namespace pogue
