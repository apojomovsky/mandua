// What devices tell about themselves and each other, as signed statements. A
// record of the server holds one, sealed: 64 bytes of signature, and JSON.
#include "mandua/sync/devices.h"

#include <sodium.h>

#include <algorithm>
#include <cstdint>
#include <map>
#include <stdexcept>
#include <tuple>
#include <utility>

#include <nlohmann/json.hpp>

#include "mandua/dates.h"
#include "mandua/places.h"

#include "sync/crypto.h"
#include "sync/kept_devices.h"
#include "sync/secret_files.h"
#include "sync/state.h"

namespace mandua::sync {
namespace {

using Clock = std::chrono::system_clock;
using Json = nlohmann::json;

// Folder of the private keys, among the secrets of the user.
constexpr const char* kKeys = "devices";
// Settings of the folder.
constexpr const char* kDevice = "device";
constexpr const char* kCheckedIn = "checked_in";
constexpr const char* kKept = "devices";
// Kinds of statements: a device about itself, and any about the name of one.
constexpr const char* kCard = "device";
constexpr const char* kName = "name";
// How each form is written, in the order of DeviceForm.
constexpr const char* kForms[] = {"computer", "phone", "tablet"};
constexpr std::int64_t kBetweenCheckIns = 3600;
constexpr std::size_t kIdBytes = 16;
constexpr std::size_t kLongestName = 60;
constexpr int kAttempts = 5;

struct Self {
  std::string id;
  std::string public_key;
  std::string secret_key;
};

struct Statement {
  std::string record;
  std::int64_t revision = 0;
  Json body;
};

using Statements = std::vector<Statement>;

std::int64_t Seconds(Clock::time_point time) {
  return std::chrono::duration_cast<std::chrono::seconds>(
             time.time_since_epoch())
      .count();
}

Clock::time_point Time(std::int64_t seconds) {
  // Beyond this a clock would overflow, whatever another device says.
  constexpr std::int64_t last = 4102444800;
  return Clock::time_point(
      std::chrono::seconds(std::clamp<std::int64_t>(seconds, 0, last)));
}

std::string IdOf(std::string_view public_key) {
  return Hex(Hash(public_key, {}).substr(0, kIdBytes));
}

Self FromSeed(const std::string& seed) {
  Initialize();
  if (seed.size() != crypto_sign_SEEDBYTES) {
    throw std::runtime_error(Tr("The key of this device is damaged"));
  }
  Self self;
  self.public_key.resize(crypto_sign_PUBLICKEYBYTES);
  self.secret_key.resize(crypto_sign_SECRETKEYBYTES);
  crypto_sign_seed_keypair(Bytes(self.public_key), Bytes(self.secret_key),
                           Bytes(seed));
  self.id = IdOf(self.public_key);
  return self;
}

// Nothing if this folder has no identity in this vault, as when it was copied
// from another computer.
std::optional<Self> FindSelf(const State& state, const VaultKey& key) {
  const auto name = state.Setting(kDevice);
  const auto json = name ? ReadSecret(kKeys, *name) : std::nullopt;
  if (!json || json->value("vault_id", "") != key.vault_id) return std::nullopt;
  return FromSeed(Unhex(json->value("seed", "")));
}

Self MakeSelf(State& state, const VaultKey& key) {
  const auto before = state.Setting(kDevice);
  const auto name = NewSecretName();
  const auto seed = RandomBytes(crypto_sign_SEEDBYTES);
  WriteSecret(kKeys, name, {{"vault_id", key.vault_id}, {"seed", Hex(seed)}});
  state.Set(kDevice, name);
  state.Drop(kCheckedIn);
  if (before) RemoveSecret(kKeys, *before);
  return FromSeed(seed);
}

// A path cannot have these bytes, so no file has the identifier of a record.
std::string RecordId(const VaultKey& key, std::string_view kind,
                     std::string_view about) {
  std::string name(1, '\0');
  name += kind;
  name += '\0';
  name += about;
  return ObjectId(key, name);
}

// What is signed, so that a signature is of no use elsewhere.
std::string Signed(const VaultKey& key, std::string_view body) {
  return "mandua statement 1\n" + key.vault_id + '\n' + std::string(body);
}

std::string Write(const Self& self, const VaultKey& key, Json body) {
  body["by"] = self.id;
  const auto text = body.dump(-1, ' ', false, Json::error_handler_t::replace);
  const auto message = Signed(key, text);
  std::string signature(crypto_sign_BYTES, '\0');
  crypto_sign_detached(Bytes(signature), nullptr, Bytes(message),
                       message.size(), Bytes(self.secret_key));
  return signature + text;
}

bool IsSignedBy(const std::string& public_key, const VaultKey& key,
                std::string_view statement) {
  if (public_key.size() != crypto_sign_PUBLICKEYBYTES) return false;
  const auto message = Signed(key, statement.substr(crypto_sign_BYTES));
  return crypto_sign_verify_detached(Bytes(statement), Bytes(message),
                                     message.size(), Bytes(public_key)) == 0;
}

// Names come from other devices, and go to a terminal among other places.
std::string Clean(std::string_view name) {
  std::string clean;
  for (const char c : name) {
    const auto byte = static_cast<unsigned char>(c);
    clean += byte < 0x20 || byte == 0x7f ? ' ' : c;
  }
  // Also C1 controls, which some terminals obey.
  for (std::size_t i = 0; i + 1 < clean.size(); ++i) {
    if (clean[i] == '\xc2' && static_cast<unsigned char>(clean[i + 1]) < 0xa0) {
      clean.replace(i, 2, " ");
    }
  }
  const auto first = clean.find_first_not_of(' ');
  if (first == std::string::npos) return {};
  clean = clean.substr(first, clean.find_last_not_of(' ') - first + 1);
  // Counted in characters, and never cut inside one.
  std::size_t characters = 0;
  for (std::size_t i = 0; i < clean.size(); ++i) {
    if ((static_cast<unsigned char>(clean[i]) & 0xc0U) == 0x80U) continue;
    if (++characters > kLongestName) {
      clean.resize(i);
      break;
    }
  }
  return clean;
}

const char* Text(DeviceForm form) {
  return kForms[static_cast<std::size_t>(form)];
}

DeviceForm FormOf(const std::string& text) {
  const auto* const at = std::find(std::begin(kForms), std::end(kForms), text);
  if (at == std::end(kForms)) throw std::runtime_error("unknown form");
  return static_cast<DeviceForm>(at - std::begin(kForms));
}

// What the server has that is well signed. Kinds of later versions are left
// out. Empty if it does not keep records.
std::optional<Statements> Read(Remote& remote, const VaultKey& key) {
  const auto records = remote.ListRecords();
  if (!records) return std::nullopt;
  std::vector<std::pair<Statement, std::string>> found;
  std::map<std::string, std::string> keys;
  for (const auto& record : *records) {
    const auto blob = remote.GetRecord(record.id);
    if (!blob) continue;
    auto text = Unseal(key, record.id, blob->data);
    if (text.size() < crypto_sign_BYTES) continue;
    auto body = Json::parse(text.substr(crypto_sign_BYTES), nullptr, false);
    try {
      const auto kind = body.at("kind").get<std::string>();
      const auto about = body.at("about").get<std::string>();
      const auto by = body.at("by").get<std::string>();
      static_cast<void>(body.at("count").get<std::int64_t>());
      static_cast<void>(body.at("name").get<std::string>());
      if (RecordId(key, kind, about) != record.id) continue;
      if (kind == kCard) {
        static_cast<void>(body.at("joined").get<std::int64_t>());
        static_cast<void>(body.at("seen").get<std::int64_t>());
        static_cast<void>(FormOf(body.at("form").get<std::string>()));
        if (Clean(body.at("system").get<std::string>()).empty()) continue;
        const auto theirs = Unhex(body.at("key").get<std::string>());
        if (by != about || IdOf(theirs) != about) continue;
        keys.emplace(about, theirs);
      } else if (kind != kName) {
        continue;
      }
    } catch (const std::exception&) {
      continue;
    }
    found.emplace_back(Statement{record.id, blob->revision, std::move(body)},
                       std::move(text));
  }
  Statements valid;
  for (auto& [statement, text] : found) {
    const auto signer = keys.find(statement.body["by"].get<std::string>());
    if (signer != keys.end() && IsSignedBy(signer->second, key, text)) {
      valid.push_back(std::move(statement));
    }
  }
  return valid;
}

const Statement* Find(const Statements& statements, const std::string& record) {
  const auto at = std::find_if(statements.begin(), statements.end(),
                               [&record](const Statement& statement) {
                                 return statement.record == record;
                               });
  return at == statements.end() ? nullptr : &*at;
}

// The revision of a record, whatever is in it.
std::int64_t RevisionOf(Remote& remote, const std::string& record) {
  const auto records = remote.ListRecords();
  for (const auto& known : records.value_or(std::vector<RemoteObject>())) {
    if (known.id == record) return known.revision;
  }
  return 0;
}

// Writes the card of this device, keeping since when it is here.
void Announce(Remote& remote, const VaultKey& key, const Self& self) {
  const auto record = RecordId(key, kCard, self.id);
  const auto now = Seconds(Clock::now());
  for (int attempt = 0; attempt < kAttempts; ++attempt) {
    std::int64_t joined = now;
    std::int64_t count = 0;
    const auto revision = RevisionOf(remote, record);
    if (revision != 0) {
      if (const auto blob = remote.GetRecord(record)) {
        try {
          const auto text = Unseal(key, record, blob->data);
          const auto body = Json::parse(text.substr(crypto_sign_BYTES));
          joined = body.at("joined").get<std::int64_t>();
          count = body.at("count").get<std::int64_t>();
        } catch (const std::exception&) {
          // Damaged, so it is written anew.
          joined = now;
        }
      }
    }
    const Json card = {{"kind", kCard},
                       {"about", self.id},
                       {"count", count + 1},
                       {"key", Hex(self.public_key)},
                       {"name", Clean(CurrentPlaces().device_name)},
                       {"system", CurrentPlaces().device_system},
                       {"form", Text(CurrentPlaces().device_form)},
                       {"joined", joined},
                       {"seen", now}};
    if (remote.PutRecord(record, revision,
                         Seal(key, record, Write(self, key, card)))) {
      return;
    }
  }
}

}  // namespace

void CheckIn(const std::filesystem::path& root, Remote& remote,
             const VaultKey& key) {
  if (!KeepsSecrets()) return;
  State state(root);
  auto self = FindSelf(state, key);
  if (!self) self = MakeSelf(state, key);
  const auto now = Seconds(Clock::now());
  if (const auto before = state.Setting(kCheckedIn)) {
    const auto passed = now - std::strtoll(before->c_str(), nullptr, 10);
    if (passed >= 0 && passed < kBetweenCheckIns) return;
  }
  if (remote.ListRecords()) Announce(remote, key, *self);
  state.Set(kCheckedIn, std::to_string(now));
}

std::optional<std::vector<Device>> ListDevices(
    const std::filesystem::path& root, Remote& remote, const VaultKey& key) {
  const auto self = FindSelf(State(root), key);
  auto statements = Read(remote, key);
  if (!statements) return std::nullopt;
  if (self && Find(*statements, RecordId(key, kCard, self->id)) == nullptr) {
    // The server was updated, or restored, since this device last told.
    Announce(remote, key, *self);
    statements = Read(remote, key);
    if (!statements) return std::nullopt;
  }
  std::vector<Device> devices;
  for (const auto& [record, revision, body] : *statements) {
    if (body["kind"] != kCard) continue;
    Device device;
    device.id = body["about"].get<std::string>();
    device.joined = Time(body["joined"].get<std::int64_t>());
    device.seen = Time(body["seen"].get<std::int64_t>());
    device.ours = self && self->id == device.id;
    const auto* named = Find(*statements, RecordId(key, kName, device.id));
    if (named != nullptr) {
      device.name = Clean(named->body["name"].get<std::string>());
    }
    if (device.name.empty()) {
      device.name = Clean(body["name"].get<std::string>());
    }
    if (device.name.empty()) device.name = Tr("Unnamed device");
    device.system = Clean(body["system"].get<std::string>());
    device.form = FormOf(body["form"].get<std::string>());
    devices.push_back(std::move(device));
  }
  std::sort(devices.begin(), devices.end(), [](const auto& a, const auto& b) {
    return std::tie(b.ours, b.seen, a.name, a.id) <
           std::tie(a.ours, a.seen, b.name, b.id);
  });
  return devices;
}

void RenameDevice(const std::filesystem::path& root, Remote& remote,
                  const VaultKey& key, std::string_view id,
                  std::string_view name) {
  const auto clean = Clean(name);
  if (clean.empty()) throw std::invalid_argument(Tr("Give it a name"));
  const auto self = FindSelf(State(root), key);
  if (!self) {
    throw std::runtime_error(
        Tr("Synchronize once first, so that the others know this device"));
  }
  const std::string about(id);
  const auto record = RecordId(key, kName, about);
  for (int attempt = 0; attempt < kAttempts; ++attempt) {
    const auto statements = Read(remote, key);
    if (!statements || !Find(*statements, RecordId(key, kCard, about))) {
      throw std::runtime_error(Tr("That device is not known any more"));
    }
    const auto* before = Find(*statements, record);
    const auto count =
        before == nullptr ? 0 : before->body["count"].get<std::int64_t>();
    const Json body = {{"kind", kName},
                       {"about", about},
                       {"count", count + 1},
                       {"name", clean}};
    if (remote.PutRecord(record, RevisionOf(remote, record),
                         Seal(key, record, Write(*self, key, body)))) {
      return;
    }
  }
  throw std::runtime_error(Tr("The server is busy; try again"));
}

std::string SeenLabel(const Device& device, Clock::time_point now) {
  if (device.ours) return Tr("This device");
  const auto hours =
      std::chrono::duration_cast<std::chrono::hours>(now - device.seen).count();
  // It tells once an hour, so less than two is as good as now.
  if (hours < 2) return Tr("In use lately");
  if (hours < 24) return Tr("Seen {0} h ago", hours);
  const auto days = static_cast<std::size_t>(hours / 24);
  return Trn(days, "Seen {0} day ago", "Seen {0} days ago");
}

std::string DeviceLabel(const Device& device, Clock::time_point now) {
  return device.system + " · " + SeenLabel(device, now);
}

std::string DeviceListNote(const DeviceListState& state,
                           Clock::time_point now) {
  if (state.busy) return Tr("Looking for changes…");
  if (!state.unreachable) {
    return state.error.empty() ? Tr("Up to date") : state.error;
  }
  if (!state.known) {
    return Tr(
        "Your always-on device cannot be reached. The others will "
        "appear when it can.");
  }
  const auto moment = [](Clock::time_point time) {
    return MomentOf(std::chrono::floor<std::chrono::minutes>(time));
  };
  const auto known = moment(*state.known);
  if (known.day == moment(now).day) {
    return Tr(
        "Your always-on device cannot be reached. This is the list from "
        "{0}.",
        WriteTime(known.time));
  }
  return Tr("Your always-on device cannot be reached. This is the list of {0}.",
            LongDay(known.day));
}

void KeepDevices(const std::filesystem::path& root, const VaultKey& key,
                 const std::vector<Device>& devices, Clock::time_point now) {
  Json list = Json::array();
  for (const auto& device : devices) {
    list.push_back({{"id", device.id},
                    {"name", device.name},
                    {"system", device.system},
                    {"form", Text(device.form)},
                    {"joined", Seconds(device.joined)},
                    {"seen", Seconds(device.seen)},
                    {"ours", device.ours}});
  }
  const Json kept = {
      {"vault_id", key.vault_id}, {"known", Seconds(now)}, {"devices", list}};
  State(root).Set(kKept,
                  kept.dump(-1, ' ', false, Json::error_handler_t::replace));
}

DeviceListState KeptDevices(const std::filesystem::path& root,
                            const VaultKey& key) {
  DeviceListState state;
  const auto text = State(root).Setting(kKept);
  const auto kept = Json::parse(text.value_or(""), nullptr, false);
  try {
    if (kept.at("vault_id").get<std::string>() == key.vault_id) {
      for (const auto& each : kept.at("devices")) {
        state.devices.push_back({each.at("id").get<std::string>(),
                                 each.at("name").get<std::string>(),
                                 each.at("system").get<std::string>(),
                                 FormOf(each.at("form").get<std::string>()),
                                 Time(each.at("joined").get<std::int64_t>()),
                                 Time(each.at("seen").get<std::int64_t>()),
                                 each.at("ours").get<bool>()});
      }
      state.known = Time(kept.at("known").get<std::int64_t>());
    }
  } catch (const std::exception&) {
    // It is only what to show until there is an answer.
    state = {};
  }
  if (state.devices.empty()) {
    const auto& places = CurrentPlaces();
    Device self;
    self.name = Clean(places.device_name);
    if (self.name.empty()) self.name = Tr("Unnamed device");
    self.system = places.device_system;
    self.form = places.device_form;
    self.ours = true;
    state.devices.push_back(std::move(self));
    state.known.reset();
  }
  return state;
}

}  // namespace mandua::sync
