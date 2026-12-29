// The scores of this computer's players on a title's leaderboards: see leaderboard_store.h.
// Copyright (C) 2026 Geoff Woollams. GNU General Public License 3 or later.
#include "xenia/net/leaderboard_store.h"

#include <chrono>
#include <cmath>
#include <fstream>
#include <iterator>
#include <system_error>
#include <utility>

#include "third_party/rapidjson/include/rapidjson/document.h"
#include "third_party/rapidjson/include/rapidjson/stringbuffer.h"
#include "third_party/rapidjson/include/rapidjson/writer.h"
#include "xenia/base/logging.h"

namespace xe::net {
namespace {

using Value = rapidjson::Value;

// Larger than any title's scores. What is larger isn't read.
constexpr std::uintmax_t kMaxFile = 16 << 20;

const Value* Member(const Value& object, const char* name, bool (Value::*is)() const) {
  const auto found = object.FindMember(name);
  return found != object.MemberEnd() && (found->value.*is)() ? &found->value : nullptr;
}

std::string Text(const Value& value) { return {value.GetString(), value.GetStringLength()}; }

std::optional<Standing> Parse(const Value& row) {
  const Value* name = Member(row, "name", &Value::IsString);
  const Value* gamertag = Member(row, "gamertag", &Value::IsString);
  const Value* xuid = Member(row, "xuid", &Value::IsUint64);
  const Value* columns = Member(row, "columns", &Value::IsArray);
  if (!name || !gamertag || !xuid || !columns) {
    return std::nullopt;
  }
  Standing standing;
  standing.view_name = Text(*name);
  standing.gamertag = Text(*gamertag);
  standing.xuid = xuid->GetUint64();
  standing.hidden = Member(row, "hidden", &Value::IsTrue);
  standing.lowest_first = Member(row, "lowest_first", &Value::IsTrue);
  standing.rating_hidden = Member(row, "rating_hidden", &Value::IsTrue);
  if (const Value* rating = Member(row, "rating", &Value::IsInt64)) {
    standing.rating = rating->GetInt64();
  }
  if (const Value* updated = Member(row, "updated", &Value::IsInt64)) {
    standing.updated_at = updated->GetInt64();
  }
  for (const Value& each : columns->GetArray()) {
    if (!each.IsObject()) {
      return std::nullopt;
    }
    const Value* id = Member(each, "id", &Value::IsUint);
    const Value* type = Member(each, "type", &Value::IsUint);
    const Value* title = Member(each, "name", &Value::IsString);
    const Value* number = Member(each, "value", &Value::IsNumber);
    if (!id || id->GetUint() > UINT16_MAX || !type || type->GetUint() > UINT8_MAX || !title || !number) {
      return std::nullopt;
    }
    Standing::Column column{uint16_t(id->GetUint()), uint8_t(type->GetUint()), int64_t(0), Text(*title),
                            Member(each, "hidden", &Value::IsTrue) != nullptr};
    if (number->IsInt64()) {
      column.value = number->GetInt64();
    } else {
      column.value = number->GetDouble();
    }
    standing.columns.push_back(std::move(column));
  }
  return standing;
}

}  // namespace

LeaderboardStore::LeaderboardStore(PlayerFile player_file)
    : player_file_(std::move(player_file)), thread_([this](std::stop_token stop) { Run(stop); }) {}

LeaderboardStore::~LeaderboardStore() = default;

LeaderboardStore::Views& LeaderboardStore::Find(std::string_view player) {
  const auto found = players_.find(player);
  if (found != players_.end()) {
    return found->second;
  }
  Views& views = players_[std::string(player)];
  const std::filesystem::path path = player_file_(player);
  std::error_code error;
  const auto size = std::filesystem::file_size(path, error);
  if (error) {
    return views;
  }
  rapidjson::Document document;
  if (size <= kMaxFile) {
    std::ifstream in(path, std::ios::binary);
    const std::string text{std::istreambuf_iterator<char>(in), {}};
    // (iterative, as deep nesting would use up the stack otherwise)
    document.Parse<rapidjson::kParseIterativeFlag | rapidjson::kParseFullPrecisionFlag>(text.data(), text.size());
  }
  if (size > kMaxFile || document.HasParseError() || !document.IsArray()) {
    // Kept aside, as the next score would replace it
    auto aside = path;
    aside += ".damaged";
    std::filesystem::rename(path, aside, error);
    XELOGW("Leaderboards: the player's scores can't be read, and are kept as {}", aside.filename().string());
    return views;
  }
  for (const Value& row : document.GetArray()) {
    const Value* view = row.IsObject() ? Member(row, "view", &Value::IsUint) : nullptr;
    auto standing = view ? Parse(row) : std::nullopt;
    if (standing) {
      views.insert_or_assign(view->GetUint(), *std::move(standing));
    } else {
      XELOGW("Leaderboards: a damaged score is left out");
    }
  }
  return views;
}

bool LeaderboardStore::Save(std::string_view player, const Views& views) {
  rapidjson::StringBuffer buffer;
  rapidjson::Writer<rapidjson::StringBuffer> writer(buffer);
  const auto text = [&](const char* key, const std::string& value) {
    writer.Key(key);
    writer.String(value.data(), rapidjson::SizeType(value.size()));
  };
  const auto flag = [&](const char* key, bool value) {
    if (value) {
      writer.Key(key);
      writer.Bool(true);
    }
  };
  writer.StartArray();
  for (const auto& [view, standing] : views) {
    writer.StartObject();
    writer.Key("view");
    writer.Uint(view);
    text("name", standing.view_name);
    text("gamertag", standing.gamertag);
    writer.Key("xuid");
    writer.Uint64(standing.xuid);
    flag("hidden", standing.hidden);
    flag("lowest_first", standing.lowest_first);
    flag("rating_hidden", standing.rating_hidden);
    if (standing.rating) {
      writer.Key("rating");
      writer.Int64(*standing.rating);
    }
    writer.Key("updated");
    writer.Int64(standing.updated_at);
    writer.Key("columns");
    writer.StartArray();
    for (const Standing::Column& column : standing.columns) {
      writer.StartObject();
      writer.Key("id");
      writer.Uint(column.id);
      writer.Key("type");
      writer.Uint(column.type);
      text("name", column.name);
      flag("hidden", column.hidden);
      writer.Key("value");
      if (const auto* integer = std::get_if<int64_t>(&column.value)) {
        writer.Int64(*integer);
      } else {
        const double number = std::get<double>(column.value);
        writer.Double(std::isfinite(number) ? number : 0.0);
      }
      writer.EndObject();
    }
    writer.EndArray();
    writer.EndObject();
  }
  writer.EndArray();

  const std::filesystem::path path = player_file_(player);
  std::error_code error;
  std::filesystem::create_directories(path.parent_path(), error);
  // Whole or not at all
  auto partial = path;
  partial += ".partial";
  std::ofstream out(partial, std::ios::binary | std::ios::trunc);
  out.write(buffer.GetString(), std::streamsize(buffer.GetSize()));
  out.close();
  if (!out) {
    error = std::make_error_code(std::errc::io_error);
  } else {
    std::filesystem::rename(partial, path, error);
  }
  if (error) {
    XELOGW("Leaderboards: the player's scores can't be kept: {}", error.message());
  }
  return !error;
}

bool LeaderboardStore::Write(std::string_view player, uint32_t view, Update update) {
  std::lock_guard lock(mutex_);
  Views& views = Find(player);
  const auto current = views.find(view);
  auto standing = update(current != views.end() ? &current->second : nullptr);
  if (!standing) {
    return true;
  }
  standing->updated_at =
      std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
  views.insert_or_assign(view, *std::move(standing));
  return Save(player, views);
}

bool LeaderboardStore::Reset(std::string_view player, uint32_t view) {
  std::lock_guard lock(mutex_);
  Views& views = Find(player);
  return !views.erase(view) || Save(player, views);
}

void LeaderboardStore::Read(uint32_t view, const std::vector<std::string>& players, ReadDone done) {
  std::vector<Standing> standings;
  {
    std::lock_guard lock(mutex_);
    for (const std::string& player : players) {
      const Views& views = Find(player);
      const auto found = views.find(view);
      if (found != views.end()) {
        standings.push_back(found->second);
      }
    }
    answers_.push_back([standings = std::move(standings), done = std::move(done)] { done(standings, true); });
  }
  wake_.notify_one();
}

void LeaderboardStore::Run(std::stop_token stop) {
  std::unique_lock lock(mutex_);
  while (wake_.wait(lock, stop, [this] { return !answers_.empty(); }) && !stop.stop_requested()) {
    const auto answer = std::move(answers_.front());
    answers_.pop_front();
    lock.unlock();
    answer();
    lock.lock();
  }
}

}  // namespace xe::net
