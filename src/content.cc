#include "content.h"

#include <fcntl.h>
#include <linux/fs.h>
#include <strings.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <memory>
#include <optional>
#include <set>

#include "games.h"
#include "third_party/fmt/include/fmt/format.h"
#include "third_party/mbedtls/include/mbedtls/sha1.h"
#include "third_party/rapidjson/include/rapidjson/prettywriter.h"
#include "third_party/rapidjson/include/rapidjson/stringbuffer.h"
#include "third_party/utfcpp/source/utf8.h"
#include "xenia/base/logging.h"
#include "xenia/base/math.h"
#include "xenia/cpu/xex_module.h"
#include "xenia/vfs/devices/disc_image_device.h"
#include "xenia/vfs/devices/disc_image_entry.h"
#include "xenia/vfs/devices/disc_zarchive_device.h"
#include "xenia/vfs/devices/host_path_device.h"
#include "xenia/vfs/devices/xcontent_container_device.h"
#include "xenia/vfs/entry.h"
#include "xenia/vfs/file.h"
#include "xenia/vfs/stfs_metadata.h"

namespace fs = std::filesystem;

namespace pogue {

namespace {

using Json = rapidjson::PrettyWriter<rapidjson::StringBuffer>;
using Device = xe::vfs::XContentContainerDevice;

constexpr uint32_t kExtra = uint32_t(xe::XContentType::kMarketplaceContent);
constexpr uint32_t kUpdate = uint32_t(xe::XContentType::kInstaller);
constexpr uint64_t kBlock = 0x1000;
// The longest name a game can be told
constexpr size_t kLongestName = 42;

struct Item {
  fs::path path;
  uint32_t type = 0;
  uint32_t title_id = 0;
  uint32_t media_id = 0;
  uint64_t size = 0;
  std::string name;
  std::string game;
  std::string file;  // what it is called where it is installed
  bool whole = true;
  // Of one that is a file on a disc, whose image |path| is
  std::shared_ptr<xe::vfs::Device> disc;
  xe::vfs::Entry* entry = nullptr;
  std::optional<uint64_t> offset;  // in the image, where it lies there in one piece
};

// What everybody on the console has
fs::path Place() { return DataFolder() / "content" / "0000000000000000"; }

fs::path PlaceOf(const Item& item) {
  return Place() / fmt::format("{:08X}", item.title_id) / fmt::format("{:08X}", item.type) / item.file;
}

bool IsHex(const std::string& text, size_t length) {
  return text.size() == length && text.find_first_not_of("0123456789abcdefABCDEF") == text.npos;
}

bool IsFileName(const std::string& name) {
  return !name.empty() && name.size() <= kLongestName && name[0] != '.' &&
         std::all_of(name.begin(), name.end(), [](unsigned char c) { return c > ' ' && c < 0x7F && !std::strchr("/\\:*?\"<>|", c); });
}

// How many blocks a package has with this many of its own, whose lists of |copies| are in between
uint64_t Blocks(uint64_t own, uint64_t copies) {
  uint64_t all = own;
  for (uint64_t each : {170, 170 * 170, 170 * 170 * 170}) {
    all += (own + each - 1) / each * copies;
    if (own <= each) {
      break;
    }
  }
  return all;
}

// The package itself, to be read
std::unique_ptr<Device> Open(const Item& item) {
  return item.entry ? Device::CreateContentDevice("", item.entry) : Device::CreateContentDevice("", item.path);
}

// |name|: what the file is called, whose first |size| bytes are there
std::optional<Item> Describe(const fs::path& path, const xe::vfs::XContentContainerHeader* header, const std::string& name, uint64_t size) {
  if (!header || !header->content_header.is_magic_valid()) {
    return {};
  }
  const auto about = xe::vfs::ExtractStfsMetadata(*header, SystemLanguage());
  if (!about || (about->content_type != kExtra && about->content_type != kUpdate) || !about->title_id) {
    return {};
  }
  Item item{path, about->content_type, about->title_id, about->media_id, size, about->display_name, about->title_name};
  // The console calls it by what is in it, whatever the player's file is called
  std::string id;
  for (const uint8_t byte : header->content_header.content_id) {
    id += fmt::format("{:02X}", byte);
  }
  if (id.find_first_not_of('0') != id.npos) {
    item.file = (id + fmt::format("{:08X}", item.title_id)).substr(0, kLongestName);
  } else if (IsFileName(name)) {
    item.file = name;
  }
  const auto& metadata = header->content_metadata;
  item.whole = !item.file.empty() && metadata.volume_type == xe::vfs::XContentVolumeType::kStfs &&
               item.size >= xe::round_up(uint64_t(header->content_header.header_size), kBlock) +
                                Blocks(metadata.volume_descriptor.stfs.total_block_count, header->is_package_readonly() ? 1 : 2) * kBlock;
  return item;
}

std::optional<Item> ReadItem(const fs::path& path) try {
  const auto header = Device::ReadContainerHeader(path);
  return header ? Describe(path, header.get(), path.filename().string(), fs::file_size(path)) : std::nullopt;
} catch (const std::exception&) {
  return {};
}

std::string Extension(const fs::path& path) {
  std::string extension = path.extension().string();
  std::transform(extension.begin(), extension.end(), extension.begin(), [](unsigned char c) { return std::tolower(c); });
  return extension;
}

// What a game is on: a disc's image, an unpacked disc or a package
std::unique_ptr<xe::vfs::Device> DiscAt(const fs::path& path) {
  const std::string extension = Extension(path);
  if (extension == ".xex") {
    return std::make_unique<xe::vfs::HostPathDevice>("", path.parent_path(), true);
  }
  if (extension == ".iso") {
    return std::make_unique<xe::vfs::DiscImageDevice>("", path);
  }
  if (extension == ".zar") {
    return std::make_unique<xe::vfs::DiscZarchiveDevice>("", path);
  }
  return Device::CreateContentDevice("", path);
}

// The packages in a folder of a disc
void SearchDisc(const fs::path& path, const std::shared_ptr<xe::vfs::Device>& disc, const xe::vfs::Entry& folder, int depth, std::vector<Item>& found) {
  for (const auto& entry : folder.children()) {
    if (entry->attributes() & xe::vfs::kFileAttributeDirectory) {
      if (depth < 12) {
        SearchDisc(path, disc, *entry, depth + 1, found);
      }
      continue;
    }
    uint64_t there = entry->size();
    std::optional<uint64_t> offset;
    if (const auto* on_image = dynamic_cast<const xe::vfs::DiscImageEntry*>(entry.get())) {
      // (an image can be cut short)
      offset = on_image->data_offset();
      there = std::min<uint64_t>(there, on_image->mmap()->size() - std::min<uint64_t>(*offset, on_image->mmap()->size()));
    }
    if (there < sizeof(xe::vfs::XContentContainerHeader)) {
      continue;
    }
    const auto header = Device::ReadContainerHeader(entry.get());
    if (auto item = Describe(path, header.get(), entry->name(), there)) {
      item->whole = item->whole && there == entry->size();
      item->disc = disc;
      item->entry = entry.get();
      item->offset = offset;
      found.push_back(std::move(*item));
    }
  }
}

void Search(const fs::path& folder, int depth, bool discs, std::vector<Item>& found);

// Those on a disc, which has them in the folder a console has them in
void SearchDisc(const fs::path& path, std::vector<Item>& found) try {
  if (Extension(path) == ".xex") {
    std::error_code error;
    for (const auto& entry : fs::directory_iterator(path.parent_path(), error)) {
      if (std::error_code error; !strcasecmp(entry.path().filename().c_str(), "content") && entry.is_directory(error)) {
        Search(entry.path(), 0, false, found);
      }
    }
    return;
  }
  const std::shared_ptr<xe::vfs::Device> disc = DiscAt(path);
  if (!disc || !disc->Initialize()) {
    return;
  }
  if (const xe::vfs::Entry* content = disc->ResolvePath("content")) {
    SearchDisc(path, disc, *content, 0, found);
  }
} catch (const std::exception&) {
  // A damaged one, which mustn't keep the others from being found
}

// |discs|: also what is on the discs there
void Search(const fs::path& folder, int depth, bool discs, std::vector<Item>& found) {
  std::vector<fs::path> files, folders;
  std::error_code error;
  fs::directory_iterator entries(folder, fs::directory_options::skip_permission_denied, error);
  for (; !error && entries != fs::directory_iterator(); entries.increment(error)) {
    std::error_code error;
    if (!utf8::is_valid(entries->path().string())) {
      continue;
    }
    if (entries->is_directory(error)) {
      if (!entries->is_symlink(error) && entries->path().extension() != ".data") {
        folders.push_back(entries->path());
      }
    } else if (entries->is_regular_file(error)) {
      files.push_back(entries->path());
    }
  }
  std::sort(files.begin(), files.end());
  std::sort(folders.begin(), folders.end());
  if (!discs && fs::exists(folder / "default.xex", error)) {
    // A disc's own content, which the game finds there by itself
    std::erase_if(folders, [](const fs::path& f) { return !strcasecmp(f.filename().c_str(), "content"); });
  }
  for (const fs::path& file : files) {
    if (auto item = ReadItem(file)) {
      found.push_back(std::move(*item));
    } else if (discs && Extension(file) != ".xex") {
      SearchDisc(file, found);
    }
  }
  if (depth < 12) {
    for (const fs::path& next : folders) {
      Search(next, depth + 1, discs, found);
    }
  }
}

std::vector<Item> At(const fs::path& given, bool discs = false) {
  std::error_code error;
  const fs::path path = fs::absolute(given, error);
  std::vector<Item> found;
  if (fs::is_directory(path, error)) {
    Search(path, 0, discs, found);
  } else if (auto item = ReadItem(path)) {
    found.push_back(std::move(*item));
  } else if (discs) {
    SearchDisc(path, found);
  }
  return found;
}

std::vector<Item> Installed(const std::string& title) {
  std::vector<Item> all;
  std::error_code error;
  for (const auto& game : fs::directory_iterator(Place(), error)) {
    const std::string id = game.path().filename().string();
    if (!IsHex(id, 8) || (!title.empty() && std::strtoul(id.c_str(), nullptr, 16) != std::strtoul(title.c_str(), nullptr, 16))) {
      continue;
    }
    for (const uint32_t type : {kExtra, kUpdate}) {
      std::error_code error;
      for (const auto& entry : fs::directory_iterator(game.path() / fmt::format("{:08X}", type), error)) {
        Item item;
        if (auto read = ReadItem(entry.path())) {
          item = std::move(*read);
        } else if (std::error_code error; entry.is_directory(error)) {
          // Unpacked by another program
          for (const auto& file : fs::recursive_directory_iterator(entry.path(), error)) {
            std::error_code error;
            item.size += file.is_regular_file(error) ? file.file_size(error) : 0;
          }
        } else {
          continue;
        }
        item.path = entry.path();
        item.type = type;
        item.title_id = uint32_t(std::strtoul(id.c_str(), nullptr, 16));
        item.file = entry.path().filename().string();
        all.push_back(std::move(item));
      }
    }
  }
  std::sort(all.begin(), all.end(), [](const Item& a, const Item& b) { return a.path < b.path; });
  return all;
}

void Add(Json& json, const char* key, const std::string& text) {
  json.Key(key);
  const std::string value = utf8::replace_invalid(text);
  json.String(value.c_str(), rapidjson::SizeType(value.size()));
}

// The headers of a program on a disc or in a package
std::vector<uint8_t> HeadersOf(std::unique_ptr<xe::vfs::Device> device, const char* name) {
  xe::vfs::File* file = nullptr;
  if (!device || !device->Initialize()) {
    return {};
  }
  xe::vfs::Entry* entry = device->ResolvePath(name);
  if (!entry || entry->Open(xe::vfs::FileAccess::kFileReadData, &file)) {
    return {};
  }
  std::vector<uint8_t> data(sizeof(xe::xex2_header));
  const auto read = [&] {
    size_t got = 0;
    return !file->ReadSync(data, 0, &got) && got == data.size();
  };
  bool good = read();
  if (good) {
    const auto* header = reinterpret_cast<const xe::xex2_header*>(data.data());
    const uint32_t size = header->header_size;
    good = header->magic == xe::cpu::kXEX2Signature && size >= sizeof(xe::xex2_header) && size <= entry->size();
    if (good) {
      data.resize(size);
      good = read();
    }
  }
  file->Destroy();
  return good ? data : std::vector<uint8_t>{};
}

std::vector<uint8_t> GameHeaders(const fs::path& path) {
  return HeadersOf(DiscAt(path), Extension(path) == ".xex" ? path.filename().c_str() : "default.xex");
}

// Whether the game's program takes this update, in the way that is decided when it starts. Nothing where that can't be told
std::optional<bool> Takes(const GameId& game, const Item& update) try {
  const std::vector<uint8_t> patch = HeadersOf(Open(update), "default.xexp");
  const std::vector<uint8_t> program = patch.empty() ? patch : GameHeaders(game.path);
  if (program.empty()) {
    return {};
  }
  const size_t signature = reinterpret_cast<const xe::xex2_header*>(program.data())->security_offset + offsetof(xe::xex2_security_info, rsa_signature);
  xe::xex2_opt_delta_patch_descriptor* about = nullptr;
  const auto* header = reinterpret_cast<const xe::xex2_header*>(patch.data());
  if (signature + 0x100 > program.size() || offsetof(xe::xex2_header, headers) + size_t(header->header_count) * sizeof(xe::xex2_opt_header) > patch.size() ||
      !xe::cpu::XexModule::GetOptHeader(header, XEX_HEADER_DELTA_PATCH_DESCRIPTOR, &about) || !about ||
      size_t(reinterpret_cast<const uint8_t*>(about) - patch.data()) + sizeof(*about) > patch.size()) {
    return {};
  }
  uint8_t digest[0x14];
  mbedtls_sha1(program.data() + signature, 0x100, digest);
  return !std::memcmp(digest, about->digest_source, sizeof(digest)) || xe::cpu::XexModule::PatchKeyFits(program, patch, false) ||
         xe::cpu::XexModule::PatchKeyFits(program, patch, true);
} catch (const std::exception&) {
  return {};
}

void Print(const std::vector<Item>& items, const std::optional<std::vector<GameId>>& games) {
  rapidjson::StringBuffer out;
  Json json(out);
  json.StartArray();
  for (const Item& item : items) {
    json.StartObject();
    Add(json, "kind", item.type == kUpdate ? "update" : "dlc");
    Add(json, "title_id", fmt::format("{:08X}", item.title_id));
    Add(json, "name", item.name);
    Add(json, "game", item.game);
    Add(json, "path", item.path.string());
    Add(json, "file", item.file);
    json.Key("size");
    json.Uint64(item.size);
    if (item.entry) {
      // On a disc, whose image |path| is
      Add(json, "inside", item.entry->path());
      if (item.offset) {
        json.Key("offset");
        json.Uint64(*item.offset);
      }
    }
    json.Key("whole");
    json.Bool(item.whole);
    std::error_code error;
    json.Key("installed");
    json.Bool(!item.file.empty() && fs::exists(PlaceOf(item), error));
    const char *fits = "unknown", *why = "";
    bool exact = false;
    if (games) {
      const auto same = [&](const GameId& game) { return game.title_id == item.title_id; };
      if (std::none_of(games->begin(), games->end(), same)) {
        fits = "no";
        why = "another-game";
      } else if (exact = std::any_of(games->begin(), games->end(), [&](const GameId& game) { return same(game) && game.media_id == item.media_id; });
                 exact || item.type == kExtra) {
        fits = "yes";
      } else {
        // Made for another edition, which some updates fit all the same
        fits = "no";
        for (const GameId& game : *games) {
          const auto takes = same(game) ? Takes(game, item) : false;
          fits = takes.value_or(false) || !std::strcmp(fits, "yes") ? "yes" : !takes ? "unknown" : fits;
        }
        why = std::strcmp(fits, "yes") ? "another-edition" : "";
      }
    }
    Add(json, "fits", fits);
    Add(json, "why", why);
    // Made for this very edition: others can fit too, and give way to it
    json.Key("exact");
    json.Bool(exact);
    json.EndObject();
  }
  json.EndArray();
  std::cout << out.GetString() << std::endl;
}

// Shares the space where the file system can. The copy never changes with the player's file
bool Copy(const fs::path& from, const fs::path& to, uint64_t before, uint64_t total, bool progress) {
  const int in = open(from.c_str(), O_RDONLY | O_CLOEXEC);
  const int out = in < 0 ? -1 : open(to.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
  bool good = out >= 0;
  if (good && ioctl(out, FICLONE, in) != 0) {
    std::vector<char> part(8 << 20);
    int told = -1;
    while (good) {
      const ssize_t got = read(in, part.data(), part.size());
      if (got < 0 && errno == EINTR) {
        continue;
      }
      if (got <= 0) {
        good = got == 0;
        break;
      }
      for (ssize_t at = 0; good && at < got;) {
        const ssize_t wrote = write(out, part.data() + at, size_t(got - at));
        good = wrote > 0 || (wrote < 0 && errno == EINTR);
        at += std::max<ssize_t>(wrote, 0);
      }
      before += uint64_t(got);
      if (const int now = int(before * 1000 / std::max<uint64_t>(total, 1)); progress && now != told) {
        told = now;
        std::printf("{\"progress\": {\"step\": \"install\", \"done\": %d, \"total\": 1000}}\n", std::min(now, 1000));
        std::fflush(stdout);
      }
    }
  }
  good = good && fsync(out) == 0;
  const int error = errno;
  if (in >= 0) {
    close(in);
  }
  if (out >= 0) {
    good = close(out) == 0 && good;
  }
  errno = error;
  return good;
}

int Install(const fs::path& path, const std::optional<std::vector<GameId>>& games, bool progress) {
  std::vector<Item> all = At(path);
  if (all.empty()) {
    PrintError("no downloadable content or update was found there");
    return 1;
  }
  std::set<fs::path> places;
  uint64_t total = 0;
  for (const Item& item : all) {
    if (games && std::none_of(games->begin(), games->end(), [&](const GameId& game) { return game.title_id == item.title_id; })) {
      PrintError("it belongs to another game: " + item.path.string());
      return 1;
    }
    // Its list of files is read too
    const auto device = item.whole ? Device::CreateContentDevice("", item.path) : nullptr;
    if (!device || !device->Initialize()) {
      PrintError("the file is damaged or incomplete: " + item.path.string());
      return 1;
    }
  }
  std::erase_if(all, [&](const Item& item) { return !places.insert(PlaceOf(item)).second; });
  const auto is_there = [](const Item& item) {
    const auto there = ReadItem(PlaceOf(item));
    return there && there->whole && there->size == item.size;
  };
  for (const Item& item : all) {
    total += is_there(item) ? 0 : item.size;
  }
  // Put together where no game looks, on the same disk
  const fs::path making = DataFolder() / "installing" / std::to_string(getpid());
  std::error_code error;
  // (what one that was stopped left)
  for (const auto& old : fs::directory_iterator(making.parent_path(), error)) {
    const int whose = std::atoi(old.path().filename().c_str());
    if (std::error_code error; whose <= 0 || whose == getpid() || !fs::exists("/proc/" + std::to_string(whose), error)) {
      fs::remove_all(old.path(), error);
    }
  }
  fs::create_directories(making, error);
  uint64_t done = 0;
  std::string failed = error ? error.message() : "";
  for (const Item& item : all) {
    if (!failed.empty()) {
      break;
    }
    if (is_there(item)) {
      continue;
    }
    const fs::path to = PlaceOf(item), part = making / item.file;
    fs::create_directories(to.parent_path(), error);
    if (error || !Copy(item.path, part, done, total, progress)) {
      failed = error ? error.message() : std::strerror(errno);
      break;
    }
    done += item.size;
    // An unpacked one, or one that was cut short, gives way
    fs::remove_all(to, error);
    fs::rename(part, to, error);
    if (error) {
      failed = error.message();
    }
  }
  fs::remove_all(making, error);
  fs::remove(making.parent_path(), error);
  if (progress) {
    std::puts("{\"progress\": null}");
  }
  if (!failed.empty()) {
    PrintError("it couldn't be installed: " + failed);
    return 1;
  }
  Print(all, games);
  return 0;
}

int Remove(const std::string& title, const std::string& file) {
  for (const Item& item : Installed(title)) {
    if (item.file != file) {
      continue;
    }
    std::error_code error;
    fs::remove_all(item.path, error);
    if (error) {
      PrintError("it couldn't be removed: " + error.message());
      return 1;
    }
    const fs::path type = item.path.parent_path(), game = type.parent_path(), about = game / "Headers" / type.filename();
    fs::remove(about / (file + ".header"), error);
    // (only those that are empty now)
    for (const fs::path& folder : {about, about.parent_path(), type, game}) {
      fs::remove(folder, error);
    }
    return 0;
  }
  PrintError("it isn't installed");
  return 1;
}

}  // namespace

std::vector<Package> Packages(const std::vector<fs::path>& paths) {
  std::vector<Package> all;
  for (const fs::path& path : paths) {
    // Of a folder with games in it, only what is beside them: a disc's own is that game's, unless the disc itself is given
    std::error_code error;
    const std::vector<Item> found = At(path, !fs::is_directory(path, error) || fs::exists(path / "default.xex", error));
    if (found.empty()) {
      XELOGW("No downloadable content or update at {}", xe::strip_pii(xe::path_to_utf8(path)));
    }
    for (const Item& item : found) {
      const auto device = item.whole ? Open(item) : nullptr;
      if (!device || !device->Initialize()) {
        XELOGW("Left out, as it is damaged or incomplete: {}", xe::strip_pii(xe::path_to_utf8(item.path)));
        continue;
      }
      XELOGI("Used where it is: {} ({:08X}, {:08X}/{})", xe::strip_pii(xe::path_to_utf8(item.path)), item.title_id, item.type, item.file);
      all.push_back({item.path, item.file, item.title_id, item.type, item.disc, item.entry});
    }
  }
  return all;
}

size_t ExtrasOnDisc(const fs::path& disc, uint32_t title_id) {
  std::vector<Item> found;
  SearchDisc(disc, found);
  return size_t(std::count_if(found.begin(), found.end(), [&](const Item& item) { return item.type == kExtra && item.title_id == title_id; }));
}

int Content(const std::vector<std::string>& args) {
  std::vector<std::string> rest;
  std::optional<std::vector<GameId>> games;
  bool progress = false, discs = false;
  for (size_t i = 0; i < args.size(); ++i) {
    if (args[i] == "--progress") {
      progress = true;
    } else if (args[i] == "--discs") {
      discs = true;
    } else if (args[i] == "--game" && i + 1 < args.size()) {
      games = GamesAt(args[++i]);
      if (games->empty()) {
        PrintError("no Xbox 360 game was found there");
        return 1;
      }
    } else if (args[i].starts_with("--")) {
      return -1;
    } else {
      rest.push_back(args[i]);
    }
  }
  const std::string what = rest.empty() ? "" : rest[0];
  if (what == "list" && rest.size() == 2) {
    Print(At(rest[1], discs), games);
    return 0;
  }
  if (what == "installed" && (rest.size() == 1 || (rest.size() == 2 && IsHex(rest[1], 8)))) {
    Print(Installed(rest.size() == 2 ? rest[1] : ""), games);
    return 0;
  }
  if (what == "install" && rest.size() == 2) {
    return Install(rest[1], games, progress);
  }
  if (what == "remove" && rest.size() == 3 && IsHex(rest[1], 8)) {
    return Remove(rest[1], rest[2]);
  }
  return -1;
}

}  // namespace pogue
