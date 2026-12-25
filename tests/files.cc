// Damaged and made-up files, without a game: each is refused, and nothing is written where it shouldn't be. Run by tests/run.sh.
// usage: xenia-pogue-files-test EMPTY_FOLDER
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <string>
#include <vector>

#include "third_party/mbedtls/include/mbedtls/sha1.h"
#include "xenia/base/byte_order.h"
#include "xenia/base/mapped_memory.h"
#include "xenia/cpu/lzx.h"
#include "xenia/cpu/processor.h"
#include "xenia/cpu/xex_module.h"
#include "xenia/gpu/shader_storage.h"
#include "xenia/kernel/util/xex2_util.h"
#include "xenia/kernel/xam/xdbf/gpd_info.h"
#include "xenia/kernel/xam/xdbf/spa_info.h"
#include "xenia/memory.h"
#include "xenia/vfs/devices/disc_image_device.h"
#include "xenia/vfs/devices/host_path_device.h"
#include "xenia/vfs/entry.h"
#include "xenia/vfs/gdfx_util.h"
#include "xenia/vfs/xex_metadata.h"

namespace fs = std::filesystem;
using Bytes = std::vector<uint8_t>;

namespace {

int failed = 0, passed = 0;

// In a process of its own, with a time and an amount of memory that a small file has no need of
void Check(const char* what, const std::function<bool()>& good) {
  std::fflush(stdout);
  const pid_t child = fork();
  if (!child) {
    alarm(20);
    _exit(good() ? 0 : 1);
  }
  int status = -1;
  waitpid(child, &status, 0);
  const bool ok = WIFEXITED(status) && !WEXITSTATUS(status);
  ++(ok ? passed : failed);
  if (!ok) {
    std::printf("FAILED: %s%s\n", what, WIFSIGNALED(status) ? (std::string(" (") + strsignal(WTERMSIG(status)) + ")").c_str() : "");
  }
}

// Whether |function| takes no more than 256 MB more than there was
bool Modest(const std::function<bool()>& function) {
  const auto most = [] {
    rusage usage = {};
    getrusage(RUSAGE_SELF, &usage);
    return usage.ru_maxrss;
  };
  const long before = most();
  return function() && most() - before < 256 * 1024;
}

template <typename T>
void Put(Bytes& to, size_t at, T value) {
  if (to.size() < at + sizeof(T)) {
    to.resize(at + sizeof(T));
  }
  xe::store_and_swap<T>(to.data() + at, value);
}

template <typename T>
void PutLittle(Bytes& to, size_t at, T value) {
  std::memcpy(to.data() + at, &value, sizeof(T));
}

void Write(const fs::path& path, const Bytes& bytes) {
  std::ofstream(path, std::ios::binary).write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
}

// A program's header of 4096 bytes with one optional header, whose value is at |kValue|, and the security info
constexpr uint32_t kHeader = 4096, kValue = 0x100, kSecurity = 0x400;
Bytes Header(uint32_t key) {
  Bytes xex(kHeader);
  Put<uint32_t>(xex, 0, 0x58455832);
  Put<uint32_t>(xex, 0x8, kHeader);
  Put<uint32_t>(xex, 0x10, kSecurity);
  Put<uint32_t>(xex, 0x14, 1);
  Put<uint32_t>(xex, 0x18, key);
  Put<uint32_t>(xex, 0x1C, kValue);
  Put<uint32_t>(xex, kSecurity + 0x4, 0x10000);
  Put<uint32_t>(xex, kSecurity + 0x110, 0x82000000);
  return xex;
}

// One whose image is compressed, in one block with |chunks|, which says it is |block_size| long
Bytes Compressed(const Bytes& chunks, uint32_t block_size, uint32_t window) {
  Bytes xex = Header(XEX_HEADER_FILE_FORMAT_INFO);
  Bytes block(24);
  block.insert(block.end(), chunks.begin(), chunks.end());
  Put<uint32_t>(xex, kValue, 36);
  Put<uint16_t>(xex, kValue + 4, 0);
  Put<uint16_t>(xex, kValue + 6, 2);
  Put<uint32_t>(xex, kValue + 8, window);
  Put<uint32_t>(xex, kValue + 12, block_size);
  mbedtls_sha1(block.data(), std::min<size_t>(block.size(), block_size), xex.data() + kValue + 16);
  xex.insert(xex.end(), block.begin(), block.end());
  return xex;
}

// A program of a page of 64 KB, of which |data_size| bytes are in the file and the rest are zeros
Bytes Program(uint32_t data_size, uint32_t blocks = 1) {
  Bytes xex = Header(XEX_HEADER_FILE_FORMAT_INFO);
  Put<uint32_t>(xex, kValue, 8 + 8 * blocks);
  Put<uint16_t>(xex, kValue + 4, 0);
  Put<uint16_t>(xex, kValue + 6, 1);
  Put<uint32_t>(xex, kValue + 8, data_size);
  Put<uint32_t>(xex, kValue + 12, 0x10000 - data_size);
  Put<uint32_t>(xex, kSecurity + 0x180, 1);
  Put<uint32_t>(xex, kSecurity + 0x184, 1 << 4 | 2);
  xex.resize(xex.size() + 64, 1);
  return xex;
}

// Whether it is refused, or with |sound| whether it isn't
bool Loads(const Bytes& xex, bool sound = false) {
  xe::Memory memory;
  if (!memory.Initialize()) {
    std::puts("no memory for a program");
    std::fflush(stdout);
    return false;
  }
  xe::cpu::Processor processor(&memory, nullptr);
  xe::cpu::XexModule module(&processor, nullptr);
  const bool loaded = module.Load("test.xex", "test.xex", xex.data(), xex.size());
  std::fflush(stdout);
  _exit(loaded != sound);  // (nothing is taken apart again)
}

void Programs(const fs::path& work) {
  Check("a sound header is read", [&] {
    Bytes xex = Header(XEX_HEADER_ORIGINAL_PE_NAME);
    Put<uint32_t>(xex, kValue, 4 + 9);
    std::memcpy(xex.data() + kValue + 4, "game.exe", 9);
    Write(work / "good.xex", xex);
    const auto got = xe::vfs::ExtractXexMetadata(work / "good.xex");
    return got && got->module_name == "game.exe";
  });
  Check("a name longer than the header", [&] {
    Bytes xex = Header(XEX_HEADER_ORIGINAL_PE_NAME);
    Put<uint32_t>(xex, kValue, 0xFFFFFFF0);
    Write(work / "name.xex", xex);
    const auto got = xe::vfs::ExtractXexMetadata(work / "name.xex");
    return got && got->module_name.size() <= kHeader;
  });
  Check("a value outside the header", [&] {
    Bytes xex = Header(XEX_HEADER_ORIGINAL_PE_NAME);
    Put<uint32_t>(xex, 0x1C, 0x7FFFFFF0);
    Write(work / "offset.xex", xex);
    const auto got = xe::vfs::ExtractXexMetadata(work / "offset.xex");
    return got && got->module_name.empty();
  });
  Check("more values than the header holds", [&] {
    Bytes xex = Header(0);
    Put<uint32_t>(xex, 0x14, 0xFFFFFFFF);
    Write(work / "count.xex", xex);
    return xe::vfs::ExtractXexMetadata(work / "count.xex").has_value();
  });
  Check("a header longer than the file", [&] {
    Bytes xex = Header(0);
    Put<uint32_t>(xex, 0x8, 0xF0000000);
    Write(work / "long.xex", xex);
    return Modest([&] { return !xe::vfs::ExtractXexMetadata(work / "long.xex"); });
  });
  Check("a program whose header is longer than it", [] {
    Bytes xex = Header(0);
    Put<uint32_t>(xex, 0x8, 0x70000000);
    return Loads(xex);
  });
  Check("a program whose security info is elsewhere", [] {
    Bytes xex = Header(0);
    Put<uint32_t>(xex, 0x10, 0x7FFFFFF0);
    return Loads(xex);
  });
  Check("a sound program", [] { return Loads(Program(64), true); });
  Check("a program with more in it than the file", [] { return Loads(Program(65)); });
  Check("a program with more blocks than its header", [] { return Loads(Program(64, 0x10000000)); });
  Check("a program with more pages than its header", [] {
    Bytes xex = Program(64);
    Put<uint32_t>(xex, kSecurity + 0x180, 0x7FFFFFFF);
    return Loads(xex);
  });
  Check("a block longer than the program", [] { return Loads(Compressed(Bytes(8), 0x40000000, 0x8000)); });
  Check("a block shorter than its own header", [] { return Loads(Compressed(Bytes(8), 4, 0x8000)); });
  Check("a chunk longer than its block", [] {
    Bytes chunks(64);
    Put<uint16_t>(chunks, 0, 0xFFFF);
    return Loads(Compressed(chunks, 24 + 64, 0x8000));
  });
}

void Compression() {
  Bytes in(64), out(0x8000), window(0x10000);
  Check("a window smaller than what is in it", [&] {
    return lzx_decompress(in.data(), in.size(), out.data(), out.size(), 0x8000, window.data(), window.size()) != 0;
  });
  Check("a window of a size that none has", [&] {
    return lzx_decompress(in.data(), in.size(), out.data(), out.size(), 0xFFFF8000, window.data(), 0x8000) != 0;
  });
  Check("an update that ends too early", [] {
    // At the end of a page, with nothing after it
    const size_t page = size_t(sysconf(_SC_PAGESIZE));
    auto* pages = static_cast<uint8_t*>(mmap(nullptr, page * 2, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0));
    mprotect(pages + page, page, PROT_NONE);
    uint8_t* const patch = pages + page - 32;
    xe::store_and_swap<uint16_t>(patch + 8, 16);
    xe::store_and_swap<uint16_t>(patch + 10, 0xFFFF);
    Bytes image(0x10000);
    return lzxdelta_apply_patch(reinterpret_cast<xe::xex2_delta_patch*>(patch), 32, 0x8000, image.data(), image.size()) != 0;
  });
}

// A disc's image with these entries in the only sector of its root, sector 33
struct Item {
  uint16_t left, right;
  uint32_t sector, length;
  uint8_t attributes;
};
Bytes Disc(const std::vector<Item>& items) {
  Bytes disc(64 * 2048);
  std::memcpy(disc.data() + 32 * 2048, xe::vfs::kGdfxMagic, xe::vfs::kGdfxMagicSize);
  PutLittle<uint32_t>(disc, 32 * 2048 + 20, 33);
  PutLittle<uint32_t>(disc, 32 * 2048 + 24, 2048);
  std::memset(disc.data() + 33 * 2048, 0xFF, 2048);
  for (size_t i = 0; i < items.size(); ++i) {
    const size_t at = 33 * 2048 + i * 16;
    PutLittle(disc, at, items[i].left);
    PutLittle(disc, at + 2, items[i].right);
    PutLittle(disc, at + 4, items[i].sector);
    PutLittle(disc, at + 8, items[i].length);
    disc[at + 12] = items[i].attributes;
    disc[at + 13] = 1;
    disc[at + 14] = uint8_t('a' + i);
  }
  return disc;
}

void Discs(const fs::path& work) {
  const auto finds = [](const Bytes& disc, const char* name) {
    const auto partition = xe::vfs::GdfxFindPartition(disc.data(), disc.size());
    return partition && xe::vfs::GdfxFindFile(disc.data(), disc.size(), *partition, name).has_value();
  };
  const auto opens = [&](const Bytes& disc) {
    Write(work / "disc.iso", disc);
    return xe::vfs::DiscImageDevice("", work / "disc.iso").Initialize();
  };
  Check("a file on a sound disc", [&] { return finds(Disc({{4, 0, 40, 10, 0}, {0, 0, 41, 10, 0}}), "b"); });
  Check("a sound disc", [&] { return opens(Disc({{4, 0, 40, 10, 0}, {0, 0, 41, 10, 0}})); });
  Check("a folder that leads back to itself", [&] { return !finds(Disc({{4, 4, 40, 10, 0}, {8, 8, 41, 10, 0}, {4, 4, 42, 10, 0}}), "z"); });
  Check("a folder in itself", [&] { return !opens(Disc({{0, 0, 33, 2048, 0x10}})); });
  Check("folders in themselves many times", [&] {
    return !opens(Disc({{0, 0, 33, 2048, 0x10}, {0, 0, 33, 2048, 0x10}, {0, 0, 33, 2048, 0x10}}));
  });
  Check("a part of a file that isn't there", [&] {
    Write(work / "part", Bytes(100));
    const auto map = xe::MappedMemory::Open(work / "part", xe::MappedMemory::Mode::kRead);
    return map && map->Slice(10, 90) && !map->Slice(10, 91) && !map->Slice(101, 0) && !map->Slice(SIZE_MAX, 2);
  });
}

// What a game makes stays in the folder it is given
void Folders(const fs::path& work) {
  const fs::path given = work / "given" / "folder";
  fs::create_directories(given);
  const auto makes = [&](const std::string& name, uint32_t attributes) {
    xe::vfs::HostPathDevice device("", given, false);
    if (!device.Initialize()) {
      return false;
    }
    return device.ResolvePath("")->CreateEntry(name, attributes) != nullptr;
  };
  Check("a file", [&] { return makes("save", xe::vfs::kFileAttributeNormal) && fs::exists(given / "save"); });
  Check("names with dots", [&] {
    return makes("..save", xe::vfs::kFileAttributeNormal) && makes("a..b", xe::vfs::kFileAttributeDirectory) && fs::exists(given / "..save");
  });
  Check("a file further up", [&] {
    return !makes("../up", xe::vfs::kFileAttributeNormal) && !makes("a..b/../../up", xe::vfs::kFileAttributeNormal) &&
           !fs::exists(work / "given" / "up");
  });
  Check("a folder further up", [&] { return !makes("../more", xe::vfs::kFileAttributeDirectory) && !fs::exists(work / "given" / "more"); });
  Check("a file anywhere", [&] {
    return !makes((work / "anywhere").string(), xe::vfs::kFileAttributeNormal) && !fs::exists(work / "anywhere");
  });
  Check("a file moved further up", [&] {
    xe::vfs::HostPathDevice device("", given, false);
    if (!device.Initialize()) {
      return false;
    }
    auto* root = device.ResolvePath("");
    auto* save = root->CreateEntry("moved", xe::vfs::kFileAttributeNormal);
    xe::X_STATUS status = save->Rename(root, "../moved", false);
    return XFAILED(status) && !fs::exists(work / "given" / "moved") && XSUCCEEDED(save->Rename(root, "again", false)) &&
           fs::exists(given / "again");
  });
}

// What the game's own database says of it
Bytes Database(uint32_t entries, uint32_t used, uint32_t offset, uint32_t size) {
  Bytes data(24 + 18 + 8 + 64);
  Put<uint32_t>(data, 0, 0x58444246);
  Put<uint32_t>(data, 4, 0x10000);
  Put<uint32_t>(data, 8, entries);
  Put<uint32_t>(data, 12, used);
  Put<uint32_t>(data, 16, 1);
  Put<uint32_t>(data, 20, 1);
  Put<uint16_t>(data, 24, 1);                  // metadata
  Put<uint64_t>(data, 26, xe::kernel::xam::kXdbfIdXach);
  Put<uint32_t>(data, 34, offset);
  Put<uint32_t>(data, 38, size);
  Put<uint32_t>(data, 50, 0x58414348);
  Put<uint32_t>(data, 54, 1);
  Put<uint32_t>(data, 58, size);
  Put<uint16_t>(data, 62, 1);
  return data;
}

void Databases() {
  using xe::kernel::xam::SpaInfo;
  const auto reads = [](Bytes data, size_t achievements) {
    SpaInfo info{std::span<uint8_t>(data)};
    info.Load();
    return info.GetAchievements().size() == achievements;
  };
  Check("a sound database", [&] { return reads(Database(1, 1, 0, 14 + 36), 1); });
  Check("an entry outside the database", [&] { return reads(Database(1, 1, 0x70000000, 50), 0); });
  Check("an entry longer than the database", [&] { return Modest([&] { return reads(Database(1, 1, 0, 0x70000000), 0); }); });
  Check("more entries than the database", [&] { return reads(Database(0x10000000, 0x10000000, 0, 50), 0); });
  Check("more achievements than there is room for", [&] {
    Bytes data = Database(1, 1, 0, 50);
    Put<uint16_t>(data, 62, 0xFFFF);
    return reads(data, 1);
  });
}

// What is kept of a game's achievements: one entry of |data| bytes, and one free place
Bytes Kept(uint32_t data, uint32_t free_count, uint32_t free_used, uint32_t free_offset, uint32_t free_size) {
  Bytes kept(24 + 18 + 8 + data);
  Put<uint32_t>(kept, 0, 0x58444246);
  Put<uint32_t>(kept, 4, 0x10000);
  Put<uint32_t>(kept, 8, 1);
  Put<uint32_t>(kept, 12, 1);
  Put<uint32_t>(kept, 16, free_count);
  Put<uint32_t>(kept, 20, free_used);
  Put<uint16_t>(kept, 24, 2);  // a picture
  Put<uint64_t>(kept, 26, 5);
  Put<uint32_t>(kept, 34, 0);
  Put<uint32_t>(kept, 38, data);
  Put<uint32_t>(kept, 42, free_offset);
  Put<uint32_t>(kept, 46, free_size);
  std::fill(kept.begin() + 50, kept.end(), uint8_t(7));
  return kept;
}

void Achievements() {
  using xe::kernel::xam::GpdInfo;
  const auto keeps = [](const Bytes& data) {
    GpdInfo info(1, data);
    if (!info.IsValid()) {
      return false;
    }
    const Bytes more(3000, 9);
    info.AddImage(6, more);
    const GpdInfo again(1, info.Serialize());
    const auto first = again.GetImage(5), second = again.GetImage(6);
    return again.IsValid() && first.size() == 5000 && std::ranges::count(first, 7) == 5000 && std::ranges::equal(second, more);
  };
  Check("sound achievements are written as they were", [] {
    const Bytes data = Kept(5000, 1, 1, 5000, 0xFFFFFFFF - 5000);
    return GpdInfo(1, data).Serialize() == data;
  });
  Check("sound achievements", [&] { return keeps(Kept(5000, 1, 1, 5000, 0xFFFFFFFF - 5000)); });
  Check("achievements that end before their entries", [&] { return keeps(Kept(5000, 1, 1, 0, 0xFFFFFFFF)); });
  Check("achievements that end nowhere", [&] { return keeps(Kept(5000, 1, 0, 0, 0)); });
  Check("achievements that end far away", [&] { return Modest([&] { return keeps(Kept(5000, 1, 1, 0xF0000000, 5)); }); });
  Check("a free place where an entry is", [] {
    // (two free places, the first where the entry is)
    Bytes data = Kept(5000, 2, 2, 0, 3000);
    data.insert(data.begin() + 50, 8, 0);
    Put<uint32_t>(data, 50, 5000);
    Put<uint32_t>(data, 54, 0xFFFFFFFF - 5000);
    GpdInfo info(1, data);
    const Bytes more(3000, 9);
    info.AddImage(6, more);
    const GpdInfo again(1, info.Serialize());
    return std::ranges::count(again.GetImage(5), 7) == 5000 && std::ranges::equal(again.GetImage(6), more);
  });
  Check("achievements without free places", [&] {
    Bytes data = Kept(5000, 0, 0, 0, 0);
    data.erase(data.begin() + 42, data.begin() + 50);
    return keeps(data);
  });
  Check("achievements with more places than the file", [] { return !GpdInfo(1, Kept(5000, 0x10000000, 1, 0, 0)).IsValid(); });
}

// Statistics and what others see of a player, with counts that the section has or hasn't room for
void Tables() {
  using xe::kernel::xam::SpaInfo;
  const auto section = [](uint64_t id, const std::vector<uint32_t>& values) {
    Bytes data(24 + 18 + 8);
    Put<uint32_t>(data, 0, 0x58444246);
    Put<uint32_t>(data, 4, 0x10000);
    for (const size_t at : {8, 12, 16, 20}) {
      Put<uint32_t>(data, at, 1);
    }
    Put<uint16_t>(data, 24, 1);
    Put<uint64_t>(data, 26, id);
    Put<uint32_t>(data, 38, uint32_t(values.size() * 4));
    for (const uint32_t value : values) {
      Put<uint32_t>(data, data.size(), value);
    }
    return data;
  };
  constexpr uint32_t kBag = 0x5850424D;
  Check("what others see", [&] {
    // A bag with a context, then one mode whose bag has a property. (The count of the modes is of two bytes, and moves the rest.)
    Bytes data = section(xe::kernel::xam::kXdbfIdXrpt, {0x58525054, 1, 0, kBag, 1, 20, 1, 0, 77});
    Bytes mode = section(0, {kBag, 1, 20, 0, 1, 88});
    Put<uint16_t>(data, data.size(), 1);
    data.insert(data.end(), mode.begin() + 50, mode.end());
    Put<uint32_t>(data, 38, uint32_t(data.size() - 50));
    SpaInfo info{std::span<uint8_t>(data)};
    info.Load();
    const auto got = info.GetPresenceMode(0);
    return got && got->properties.contains(88) && !info.GetPresenceMode(1);
  });
  Check("statistics", [&] {
    // A shared view of a column and a row, then a view that has it. (Both counts are of two bytes, and move the rest.)
    Bytes data = section(xe::kernel::xam::kXdbfIdXvc2, {0x58564332, 1, 0});
    Put<uint16_t>(data, data.size(), 1);
    for (const uint32_t value : {0x00010001u, 0u, 0u, 4u, 11u, 0u, 0u, 0u, 0u, 0u, 0u, 4u, 22u, 0u, 0u, 0u, 0u, 0u, 0u, kBag, 1u, 24u, 1u, 1u, 77u, 88u}) {
      Put<uint32_t>(data, data.size(), value);
    }
    Put<uint16_t>(data, data.size(), 1);
    for (const uint32_t value : {33u, 0u, 0u, 0u}) {
      Put<uint32_t>(data, data.size(), value);
    }
    Put<uint32_t>(data, 38, uint32_t(data.size() - 50));
    SpaInfo info{std::span<uint8_t>(data)};
    info.Load();
    const auto got = info.GetStatsView(33);
    return got && got->shared_view.column_entries.size() == 1 && got->shared_view.column_entries[0].property_id == 11 &&
           got->shared_view.row_entries.size() == 1 && got->shared_view.row_entries[0].property_id == 22 &&
           got->shared_view.property_bag.contexts.contains(77) && got->shared_view.property_bag.properties.contains(88);
  });
  Check("what players are matched by", [&] {
    Bytes data = section(xe::kernel::xam::kXdbfIdXmat, {0x584D4154, 1, 0, kBag, 1, 24, 1, 1, 77, 88});
    SpaInfo info{std::span<uint8_t>(data)};
    info.Load();
    return info.GetMatchCollection()->contexts.contains(77) && info.GetMatchCollection()->properties.contains(88);
  });
  Check("a description", [&] {
    Bytes data = section(xe::kernel::xam::kXdbfIdXsrc, {0x58535243, 1, 0, 4, 0x61626364, 100, 8, 0x01020304, 5});
    SpaInfo info{std::span<uint8_t>(data)};
    uint32_t compressed = 0, decompressed = 0;
    const uint8_t* got = info.ReadXLast(compressed, decompressed);
    return got && got[0] == 1 && got[3] == 4 && compressed == 8 && decompressed == 100;
  });
  for (const uint32_t count : {1000u, 0xFFFFFFFFu}) {
    Check("more to see than there is room for", [&] {
      Bytes data = section(xe::kernel::xam::kXdbfIdXrpt, {0x58525054, 1, 0, kBag, 1, 20, count, count});
      SpaInfo info{std::span<uint8_t>(data)};
      info.Load();
      return !info.GetPresenceMode(0);
    });
    Check("more statistics than there is room for", [&] {
      Bytes data = section(xe::kernel::xam::kXdbfIdXvc2, {0x58564332, 1, 0, count, count, count});
      SpaInfo info{std::span<uint8_t>(data)};
      info.Load();
      return !info.GetStatsView(0);
    });
    Check("a description longer than its section", [&] {
      Bytes data = section(xe::kernel::xam::kXdbfIdXsrc, {0x58535243, 1, 0, count, 5, 5});
      SpaInfo info{std::span<uint8_t>(data)};
      uint32_t compressed = 0, decompressed = 0;
      return !info.ReadXLast(compressed, decompressed);
    });
  }
  Check("a title without its data", [&] {
    Bytes data = section(xe::kernel::xam::kXdbfIdXthd, {});
    return SpaInfo{std::span<uint8_t>(data)}.title_id() == 0;
  });
}

void Shaders(const fs::path& work) {
  Check("a kept shader longer than the file", [&] {
    return Modest([&] {
      Bytes kept(sizeof(xe::gpu::ShaderStorageFileHeader));
      xe::gpu::ShaderStoredHeader header = {};
      header.ucode_dword_count = 0x7FFFFFFF;
      const auto* bytes = reinterpret_cast<const uint8_t*>(&header);
      kept.insert(kept.end(), bytes, bytes + sizeof(header));
      kept.resize(kept.size() + 100);
      Write(work / "kept.xsh", kept);
      std::FILE* file = std::fopen((work / "kept.xsh").c_str(), "rb");
      std::fseek(file, sizeof(xe::gpu::ShaderStorageFileHeader), SEEK_SET);
      const auto read = xe::gpu::ReadShaderEntries(file, [](auto...) { return true; });
      std::fclose(file);
      return read == sizeof(xe::gpu::ShaderStorageFileHeader);
    });
  });
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 2) {
    return 2;
  }
  const fs::path work = argv[1];
  Programs(work);
  Compression();
  Discs(work);
  Folders(work);
  Databases();
  Achievements();
  Tables();
  Shaders(work);
  std::printf("files: %d passed, %d failed\n", passed, failed);
  return failed != 0;
}
