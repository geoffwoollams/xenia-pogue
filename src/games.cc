#include "games.h"

#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <fstream>
#include <iostream>
#include <map>
#include <optional>

#include "content.h"
#include "processor.h"
#include "third_party/fmt/include/fmt/format.h"
#include "third_party/rapidjson/include/rapidjson/prettywriter.h"
#include "third_party/rapidjson/include/rapidjson/stringbuffer.h"
#include "third_party/utfcpp/source/utf8.h"
#include "xenia/base/string.h"
#include "xenia/emulator.h"
#include "xenia/kernel/kernel_state.h"
#include "xenia/kernel/user_module.h"
#include "xenia/kernel/util/game_info_database.h"
#include "xenia/kernel/xam/xdbf/spa_info.h"
#include "xenia/patcher/patch_db.h"
#include "xenia/vfs/iso_metadata.h"
#include "xenia/vfs/stfs_metadata.h"
#include "xenia/vfs/xex_metadata.h"
#include "xenia/vfs/zar_metadata.h"

namespace fs = std::filesystem;

namespace pogue {

namespace {

using Json = rapidjson::PrettyWriter<rapidjson::StringBuffer>;

void Add(Json& json, const char* key, const std::string& text) {
  json.Key(key);
  const std::string value = utf8::replace_invalid(text);
  json.String(value.c_str(), rapidjson::SizeType(value.size()));
}

// One disc, package or folder a game can be started from
struct Disc {
  fs::path path;
  uint32_t title_id = 0;
  uint32_t media_id = 0;
  uint32_t number = 0;
  uint32_t count = 0;
  std::string name;
  std::vector<uint8_t> icon;
};

std::string Lower(std::string text) {
  std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return std::tolower(c); });
  return text;
}

Disc FromXex(const fs::path& path, const xe::vfs::XexMetadata& xex) {
  return {path, xex.title_id, xex.media_id, xex.disc_number, xex.disc_count, {}, {}};
}

std::string Magic(const fs::path& path) {
  char magic[4] = {};
  std::ifstream file(path, std::ios::binary);
  file.read(magic, sizeof(magic));
  return std::string(magic, size_t(file.gcount()));
}

std::optional<Disc> ReadFile(const fs::path& path) try {
  const std::string extension = Lower(path.extension().string());
  if (extension == ".xex") {
    if (const auto xex = xe::vfs::ExtractXexMetadata(path)) {
      return FromXex(path, *xex);
    }
  } else if (extension == ".iso") {
    if (const auto xex = xe::vfs::ExtractIsoMetadata(path)) {
      return FromXex(path, *xex);
    }
  } else if (extension == ".zar") {
    if (const auto xex = xe::vfs::ExtractZarMetadata(path)) {
      return FromXex(path, *xex);
    }
  } else {
    // Games from the marketplace, and discs copied to the hard drive, have no extension
    const std::string magic = Magic(path);
    if (magic != "LIVE" && magic != "PIRS" && magic != "CON ") {
      return {};
    }
    const auto package = xe::vfs::ExtractStfsMetadata(path, SystemLanguage());
    if (!package) {
      return {};
    }
    switch (xe::XContentType(package->content_type)) {
      case xe::XContentType::kInstalledGame:
      case xe::XContentType::kXbox360Title:
      case xe::XContentType::kGameDemo:
      case xe::XContentType::kGameTitle:
      case xe::XContentType::kArcadeTitle:
      case xe::XContentType::kCommunityGame:
        break;
      default:
        return {};
    }
    const std::string& name = package->title_name.empty() ? package->display_name : package->title_name;
    return Disc{path,  package->title_id, package->media_id, package->disc_number, package->disc_count,
                name, package->icon_data};
  }
  return {};
} catch (const std::exception&) {
  // A damaged one, which mustn't keep the others from being found
  return {};
}

void Search(const fs::path& folder, int depth, std::vector<Disc>& found) {
  std::vector<fs::path> files, folders;
  std::error_code error;
  fs::directory_iterator entries(folder, fs::directory_options::skip_permission_denied, error);
  for (; !error && entries != fs::directory_iterator(); entries.increment(error)) {
    const fs::directory_entry& entry = *entries;
    std::error_code error;
    if (!utf8::is_valid(entry.path().string())) {
      // Its path couldn't be given as JSON
      continue;
    }
    if (entry.is_directory(error)) {
      // A link can lead anywhere, such as a Wine prefix's z: to the whole disk
      if (entry.is_symlink(error)) {
        continue;
      }
      // A package's own contents
      if (entry.path().extension() != ".data") {
        folders.push_back(entry.path());
      }
    } else if (entry.is_regular_file(error)) {
      files.push_back(entry.path());
    }
  }
  std::sort(files.begin(), files.end());
  std::sort(folders.begin(), folders.end());
  for (const fs::path& file : files) {
    if (Lower(file.filename().string()) == "default.xex") {
      // The rest of this folder is the game's own files
      if (auto disc = ReadFile(file)) {
        found.push_back(std::move(*disc));
      }
      return;
    }
  }
  for (const fs::path& file : files) {
    if (Lower(file.extension().string()) != ".xex") {
      if (auto disc = ReadFile(file)) {
        found.push_back(std::move(*disc));
      }
    }
  }
  if (depth < 12) {
    for (const fs::path& next : folders) {
      Search(next, depth + 1, found);
    }
  }
}

// What only the game's own program says: its name, its icon, and the hash patches go by
struct Program {
  std::string name;
  std::string hash;
  std::vector<uint8_t> icon;
};

Program LoadProgram(const fs::path& path) {
  host::InitFeatureFlags();
  const fs::path data = DataFolder();
  xe::Emulator emulator("", data, data / "content", data / "cache_host");
  if (XFAILED(emulator.Setup(nullptr, nullptr, false, nullptr, nullptr, nullptr)) ||
      XFAILED(emulator.MountPath(path, "\\Device\\Cdrom0"))) {
    return {};
  }
  auto* kernel = emulator.kernel_state();
  const std::string file = Lower(path.extension().string()) == ".xex" ? path.filename().string() : "default.xex";
  auto module = kernel->LoadUserModule("GAME:\\" + file, false);
  if (!module || !module->title_id()) {
    return {};
  }
  Program program;
  // Taken once its imports are linked in, as when it runs
  if (XSUCCEEDED(module->LoadContinue())) {
    module->Dump();
  }
  if (module->hash()) {
    program.hash = fmt::format("{:016X}", *module->hash());
  }
  if (const auto resources = kernel->module_xdbf(module)) {
    const xe::kernel::util::GameInfoDatabase database(resources.get());
    if (database.IsValid()) {
      program.name = database.GetTitleName(SystemLanguage());
      program.icon = database.GetIcon();
    }
  }
  return program;
}

// In a process of its own: one that can't be loaded takes only itself down, and each has the console's memory to itself
Program ReadProgram(const fs::path& path) {
  int ends[2];
  if (pipe(ends)) {
    return {};
  }
  const pid_t child = fork();
  if (!child) {
    close(ends[0]);
    // A damaged file mustn't keep Pogue waiting
    alarm(60);
    const Program program = LoadProgram(path);
    std::string all = program.hash + "\n" + program.name + "\n";
    all.append(program.icon.begin(), program.icon.end());
    for (size_t at = 0; at < all.size();) {
      const ssize_t wrote = write(ends[1], all.data() + at, all.size() - at);
      if (wrote <= 0) {
        break;
      }
      at += size_t(wrote);
    }
    _exit(0);
  }
  close(ends[1]);
  std::string all;
  char part[4096];
  for (ssize_t got; (got = read(ends[0], part, sizeof(part))) > 0;) {
    all.append(part, size_t(got));
  }
  close(ends[0]);
  if (child > 0) {
    waitpid(child, nullptr, 0);
  }
  const size_t first = all.find('\n');
  const size_t second = first == all.npos ? all.npos : all.find('\n', first + 1);
  if (second == all.npos) {
    return {};
  }
  return {all.substr(first + 1, second - first - 1), all.substr(0, first), {all.begin() + second + 1, all.end()}};
}

}  // namespace

void PrintError(const std::string& message) { std::fprintf(stderr, "xenia-pogue: %s\n", message.c_str()); }

fs::path DataFolder() {
  if (const char* folder = std::getenv("XENIA_POGUE_DATA"); folder && *folder) {
    return folder;
  }
  const char* data = std::getenv("XDG_DATA_HOME");
  const char* home = std::getenv("HOME");
  const fs::path shared = data && *data == '/' ? fs::path(data) : fs::path(home ? home : "/") / ".local/share";
  const fs::path folder = shared / "pogue/runnerdata/xenia-pogue";
  // where 0.1.0 kept everything: used as long as there is something in it and the new one isn't there
  const fs::path before = shared / "xenia-pogue";
  std::error_code error;
  if (!fs::exists(folder, error) && fs::is_directory(before, error) && !fs::is_empty(before, error) && !error) {
    return before;
  }
  return folder;
}

xe::XLanguage SystemLanguage() {
  std::string locale;
  for (const char* name : {"LC_ALL", "LC_MESSAGES", "LANG"}) {
    const char* value = std::getenv(name);
    if (value && *value) {
      locale = value;
      break;
    }
  }
  static const std::pair<const char*, int> languages[] = {
      {"ja", 2},  {"de", 3},  {"fr", 4},  {"es", 5},  {"it", 6},     {"ko", 7},     {"zh_TW", 8}, {"zh_HK", 8},
      {"zh_MO", 8}, {"pt", 9},  {"pl", 11}, {"ru", 12}, {"sv", 13}, {"tr", 14},    {"nb", 15},    {"no", 15},   {"nl", 16},
      {"zh", 17},
  };
  for (const auto& [prefix, language] : languages) {
    if (locale.starts_with(prefix)) {
      return xe::XLanguage(language);
    }
  }
  return xe::XLanguage::kEnglish;
}

std::vector<Disc> Find(const fs::path& given) {
  std::error_code error;
  const fs::path path = fs::absolute(given, error);
  std::vector<Disc> found;
  if (fs::is_directory(path, error)) {
    Search(path, 0, found);
  } else if (auto disc = ReadFile(path)) {
    found.push_back(std::move(*disc));
  }
  return found;
}

std::vector<GameId> GamesAt(const fs::path& path) {
  std::vector<GameId> all;
  for (const Disc& disc : Find(path)) {
    all.push_back({disc.path, disc.title_id, disc.media_id});
  }
  return all;
}

int PrintGames(const fs::path& given, const fs::path& icon_folder) {
  std::error_code error;
  std::vector<Disc> found = Find(given);
  // The discs of a set are one game
  std::vector<std::vector<Disc>> games;
  for (Disc& disc : found) {
    auto same = std::find_if(games.begin(), games.end(), [&](const std::vector<Disc>& game) {
      return disc.count > 1 && game[0].title_id == disc.title_id && game[0].count == disc.count &&
             std::none_of(game.begin(), game.end(), [&](const Disc& other) { return other.number == disc.number; });
    });
    if (same == games.end()) {
      games.push_back({std::move(disc)});
    } else {
      same->push_back(std::move(disc));
    }
  }
  if (games.empty()) {
    PrintError("no Xbox 360 game was found there");
    return 1;
  }

  rapidjson::StringBuffer out;
  Json json(out);
  json.StartArray();
  for (std::vector<Disc>& game : games) {
    std::sort(game.begin(), game.end(), [](const Disc& a, const Disc& b) { return a.number < b.number; });
    const Disc& first = game[0];
    Program program = ReadProgram(first.path);
    std::string name = first.name.empty() ? program.name : first.name;
    if (name.empty()) {
      const bool folder = Lower(first.path.filename().string()) == "default.xex";
      name = (folder ? first.path.parent_path().filename() : first.path.stem()).string();
    }
    json.StartObject();
    Add(json, "path", first.path.string());
    Add(json, "name", name);
    Add(json, "title_id", fmt::format("{:08X}", first.title_id));
    Add(json, "media_id", fmt::format("{:08X}", first.media_id));
    Add(json, "hash", program.hash);
    const std::vector<uint8_t>& icon = program.icon.empty() ? first.icon : program.icon;
    if (!icon_folder.empty() && !icon.empty()) {
      fs::create_directories(icon_folder, error);
      // (two games can have one title id)
      const fs::path file = icon_folder / fmt::format("{:08X}-{:08X}.png", first.title_id, first.media_id);
      std::ofstream image(file, std::ios::binary);
      if (image.write(reinterpret_cast<const char*>(icon.data()), std::streamsize(icon.size())).flush()) {
        Add(json, "icon", file.string());
      }
    }
    json.Key("discs");
    json.StartArray();
    for (const Disc& disc : game) {
      json.String(disc.path.c_str());
    }
    json.EndArray();
    // Which disc each of them is: 0 for a game that doesn't say
    json.Key("disc_numbers");
    json.StartArray();
    for (const Disc& disc : game) {
      json.Uint(disc.number);
    }
    json.EndArray();
    json.Key("disc_count");
    json.Uint(first.count);
    // A disc with some has the same program as its game's, and can be there only to install them. Those of a set never are
    json.Key("disc_extras");
    json.Uint64(first.count > 1 ? 0 : ExtrasOnDisc(first.path, first.title_id));
    json.EndObject();
  }
  json.EndArray();
  std::cout << out.GetString() << std::endl;
  return 0;
}

int PrintPatches(uint32_t title_id, uint64_t hash) {
  rapidjson::StringBuffer out;
  Json json(out);
  json.StartArray();
  std::vector<xe::patcher::PatchInfoEntry> all;
  for (const auto& file : xe::patcher::EnumeratePatchesForTitle(DataFolder() / "patches", title_id)) {
    const auto& hashes = file.entry.hashes;
    if (std::find(hashes.begin(), hashes.end(), hash) == hashes.end()) {
      continue;
    }
    for (const auto& patch : file.entry.patch_info) {
      if (std::none_of(all.begin(), all.end(), [&](const auto& other) { return other.patch_name == patch.patch_name; })) {
        all.push_back(patch);
      }
    }
  }
  for (const auto& patch : all) {
    json.StartObject();
    Add(json, "name", patch.patch_name);
    Add(json, "description", patch.patch_desc);
    Add(json, "author", patch.patch_author);
    // on unless it is turned off
    json.Key("default");
    json.Bool(patch.is_enabled);
    // those that can't be on together with it
    json.Key("clashes");
    json.StartArray();
    for (const auto& other : all) {
      if (xe::patcher::PatchesClash(patch, other)) {
        json.String(other.patch_name.c_str());
      }
    }
    json.EndArray();
    json.EndObject();
  }
  json.EndArray();
  std::cout << out.GetString() << std::endl;
  return 0;
}

}  // namespace pogue
