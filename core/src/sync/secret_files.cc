#include "sync/secret_files.h"

#include <cstddef>
#include <filesystem>
#include <fstream>
#include <system_error>

#include "mandua/files.h"
#include "mandua/places.h"

#include "sync/crypto.h"

namespace mandua::sync {
namespace {

namespace fs = std::filesystem;

constexpr std::size_t kNameBytes = 16;

// The name comes from the folder, which may be somebody else's.
bool IsName(std::string_view name) {
  return name.size() == 2 * kNameBytes &&
         name.find_first_not_of("0123456789abcdef") == std::string_view::npos;
}

fs::path PlaceOf(std::string_view kind, std::string_view name) {
  return CurrentPlaces().state / std::string(kind) / std::string(name);
}

}  // namespace

bool KeepsSecrets() {
  const auto& places = CurrentPlaces();
  return places.state.is_absolute() && places.keeps_state;
}

std::string NewSecretName() {
  return Hex(RandomBytes(kNameBytes));
}

void WriteSecret(std::string_view kind, std::string_view name,
                 const nlohmann::json& secrets) {
  const auto place = PlaceOf(kind, name);
  // Private before anything is in it, as is what is written on the way.
  fs::create_directories(place.parent_path());
  fs::permissions(place.parent_path(), fs::perms::owner_all);
  WriteFileAtomically(place, secrets.dump() + "\n");
  fs::permissions(place, fs::perms::owner_read | fs::perms::owner_write);
}

std::optional<nlohmann::json> ReadSecret(std::string_view kind,
                                         std::string_view name) {
  if (!IsName(name)) return std::nullopt;
  std::ifstream input(PlaceOf(kind, name), std::ios::binary);
  auto json = nlohmann::json::parse(input, nullptr, false);
  if (!json.is_object()) return std::nullopt;
  return json;
}

void RemoveSecret(std::string_view kind, std::string_view name) {
  if (!IsName(name)) return;
  std::error_code ignored;
  fs::remove(PlaceOf(kind, name), ignored);
}

}  // namespace mandua::sync
