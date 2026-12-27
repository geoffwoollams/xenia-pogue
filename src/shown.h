// What the console's windows and messages say to players, in the menu's language.
// scripts/prepare.sh puts it among xenia-edge's own files, as xenia/ui/shown.h.
#pragma once

#include <string>

struct ImFontAtlas;

namespace xe {
namespace ui {

// The program's: it has the translations. A text it doesn't know comes back as it is
inline std::string (*translate)(const std::string& english, const std::string& value) = nullptr;
// The program's: adds the letters of what it translated to the last font, whose own private characters are kept out
inline void (*add_letters)(ImFontAtlas* fonts, float size) = nullptr;

// The English text in the menu's language, with a value where it has {...}
inline std::string Shown(const std::string& english, const std::string& value = {}) {
  return translate ? translate(english, value) : english;
}

// A profile's name: the program's own profiles are "Player 1" and so on
inline std::string ShownName(const std::string& name) {
  return name.size() == 8 && name.starts_with("Player ") ? Shown("Player {n}", name.substr(7)) : name;
}

}  // namespace ui
}  // namespace xe
