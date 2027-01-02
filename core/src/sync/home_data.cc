#include "sync/home_data.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <exception>
#include <utility>

#include "mandua/places.h"
#include "mandua/sync/data_directory.h"

#include "sqlite.h"
#include "sync/state.h"

namespace mandua::sync {
namespace {

// Where its data is, among those of this computer, and the port it had first.
constexpr const char* kServes = "serves";
constexpr const char* kPort = "serves_port";

// All that a device can change.
constexpr std::array kTables = {"vault",       "objects", "records", "devices",
                                "invitations", "changes", "relays"};
constexpr std::array kWays = {"INSERT", "UPDATE", "DELETE"};

// Does something to the database for each way to change each table.
template <typename Text>
void ForEachWay(const std::filesystem::path& path, const Text& text) {
  const auto database = sql::Open(path);
  sqlite3_busy_timeout(database.get(), 5000);
  std::string all = "BEGIN IMMEDIATE;";
  for (const std::string table : kTables) {
    for (const std::string way : kWays) {
      all += text("held_" + table + "_" + way, table, way);
    }
  }
  sql::Execute(database.get(), (all + "COMMIT").c_str());
}

// The folder may have been copied from elsewhere, and is not to be believed.
bool IsName(std::string_view name) {
  return !name.empty() &&
         name.find_first_not_of("0123456789abcdef") == std::string_view::npos;
}

int Number(const std::string& text) {
  int number = 0;
  std::from_chars(text.data(), text.data() + text.size(), number);
  return number;
}

}  // namespace

std::string UrlHere(int port) {
  return "https://127.0.0.1:" + std::to_string(port);
}

std::string HostOf(const std::string& url) {
  const auto start = url.find("://");
  if (start == std::string::npos) return {};
  const auto from = start + 3;
  // Those of IPv6 have colons inside their brackets.
  const auto end = url.find_first_of(
      ":/",
      url[from] == '[' ? std::min(url.find(']', from), url.size()) : from);
  return url.substr(from, end - from);
}

std::filesystem::path ServedData(const std::string& name) {
  return CurrentPlaces().state / "served" / name;
}

std::optional<Served> FindServed(const std::filesystem::path& root) {
  const State state(root);
  Served served{state.Setting(kServes).value_or(""),
                Number(state.Setting(kPort).value_or(""))};
  if (!IsName(served.name) || served.port == 0 ||
      !std::filesystem::exists(ServerDatabase(ServedData(served.name)))) {
    return std::nullopt;
  }
  return served;
}

void KeepServed(const std::filesystem::path& root, const Served& served) {
  State state(root);
  state.Set(kPort, std::to_string(served.port));
  state.Set(kServes, served.name);
}

void ForgetServed(const std::filesystem::path& root) {
  State state(root);
  state.Drop(kServes);
  state.Drop(kPort);
}

Held::Held(std::filesystem::path database) : database_(std::move(database)) {
  ForEachWay(
      database_, [](const auto& name, const auto& table, const auto& way) {
        return "CREATE TRIGGER IF NOT EXISTS " + name + " BEFORE " + way +
               " ON " + table + " BEGIN SELECT RAISE(ABORT, 'moving'); END;";
      });
}

Held::~Held() {
  if (kept_) return;
  try {
    End(database_);
  } catch (const std::exception&) {
    // Serving again ends it.
  }
}

bool Held::Is(const std::filesystem::path& database) {
  const auto open = sql::Open(database);
  sqlite3_busy_timeout(open.get(), 5000);
  const auto query = sql::Prepare(open.get(),
                                  "SELECT 1 FROM sqlite_master WHERE "
                                  "type = 'trigger' AND name LIKE 'held_%'");
  return sql::Step(open.get(), query.get());
}

void Held::End(const std::filesystem::path& database) {
  ForEachWay(database, [](const auto& name, const auto&, const auto&) {
    return "DROP TRIGGER IF EXISTS " + name + ";";
  });
}

}  // namespace mandua::sync
