#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include "xenia/xbox.h"

namespace pogue {

// Where saves, profiles, caches and patches are kept
std::filesystem::path DataFolder();
xe::XLanguage SystemLanguage();
void PrintError(const std::string& message);

struct GameId {
  std::filesystem::path path;
  uint32_t title_id;
  uint32_t media_id;
};
// Which games are at or under a path: one for each disc
std::vector<GameId> GamesAt(const std::filesystem::path& path);
// Prints the Xbox 360 games at or under a path as JSON, putting their icons in icon_folder
int PrintGames(const std::filesystem::path& path, const std::filesystem::path& icon_folder);
// Prints the patches there are for exactly this build of a game as JSON
int PrintPatches(uint32_t title_id, uint64_t hash);

}  // namespace pogue
