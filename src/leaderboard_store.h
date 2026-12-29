// The scores of this computer's players on a title's leaderboards, kept in a file for each player and title.
// Copyright (C) 2026 Geoff Woollams. GNU General Public License 3 or later.
//
// In place of xenia-edge's file of this name, whose types and calls the kernel uses, and which keeps them on the internet.
#ifndef XENIA_NET_LEADERBOARD_STORE_H_
#define XENIA_NET_LEADERBOARD_STORE_H_

#include <array>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <stop_token>
#include <string>
#include <string_view>
#include <thread>
#include <variant>
#include <vector>

namespace xe::net {

// A player's row on a view of a title's leaderboards.
struct Standing {
  struct Column {
    uint16_t id = 0;
    // The XUSER_DATA type the title reads it as.
    uint8_t type = 0;
    std::variant<int64_t, double> value;
    std::string name;
    bool hidden = false;
    bool operator==(const Column&) const = default;
  };

  std::string view_name;
  bool hidden = false;
  bool lowest_first = false;
  bool rating_hidden = false;
  uint64_t xuid = 0;
  std::string gamertag;
  // Players without one have no rank.
  std::optional<int64_t> rating;
  std::vector<Column> columns;
  // Filled in by the store.
  int64_t updated_at = 0;
  std::array<uint8_t, 32> player{};
  bool operator==(const Standing&) const = default;
};

// Can be used from any thread.
class LeaderboardStore {
 public:
  using PlayerFile = std::function<std::filesystem::path(std::string_view player)>;
  // Gives the new standing from the current one, null for none. Nullopt leaves it as it is.
  using Update = std::function<std::optional<Standing>(const Standing* current)>;
  using ReadDone = std::function<void(std::vector<Standing> standings, bool heard)>;

  explicit LeaderboardStore(PlayerFile player_file);
  // No callback of a read runs once it returns.
  ~LeaderboardStore();

  // Nothing is kept elsewhere that could be lost.
  void Restore(std::string_view player) {}
  bool Write(std::string_view player, uint32_t view, Update update);
  bool Reset(std::string_view player, uint32_t view);
  // |done| runs on the store's own thread.
  void Read(uint32_t view, const std::vector<std::string>& players, ReadDone done);

 private:
  using Views = std::map<uint32_t, Standing>;
  // Under the lock.
  Views& Find(std::string_view player);
  bool Save(std::string_view player, const Views& views);
  void Run(std::stop_token stop);

  PlayerFile player_file_;
  std::mutex mutex_;
  std::condition_variable_any wake_;
  std::map<std::string, Views, std::less<>> players_;
  std::deque<std::function<void()>> answers_;
  // Last, so that it ends first
  std::jthread thread_;
};

}  // namespace xe::net

#endif  // XENIA_NET_LEADERBOARD_STORE_H_
