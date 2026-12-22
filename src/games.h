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

// Prints the Xbox 360 games at or under a path as JSON, putting their icons in icon_folder
int PrintGames(const std::filesystem::path& path, const std::filesystem::path& icon_folder);
// Prints the patches there are for exactly this build of a game as JSON
int PrintPatches(uint32_t title_id, uint64_t hash);

}  // namespace pogue
