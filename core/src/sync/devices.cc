// What devices tell about themselves and each other, as signed statements. A
// record of the server holds one, sealed: 64 bytes of signature, and JSON.
#include "mandua/sync/devices.h"

#include <sodium.h>

#include <algorithm>
#include <cstdint>
#include <map>
#include <mutex>
#include <stdexcept>
#include <tuple>
#include <utility>

#include <nlohmann/json.hpp>

#include "mandua/dates.h"
#include "mandua/places.h"
#include "mandua/sync/home_server.h"
#include "mandua/sync/sync.h"

#include "sync/changes.h"
#include "sync/crypto.h"
#include "sync/home_data.h"
#include "sync/kept_devices.h"
#include "sync/membership.h"
#include "sync/secret_files.h"
#include "sync/self.h"
#include "sync/state.h"

namespace mandua::sync {
namespace {

using Clock = std::chrono::system_clock;
using Json = nlohmann::json;

// Settings of the folder.
constexpr const char* kCheckedIn = "checked_in";
constexpr const char* kKept = "devices";
// Kinds of statements: a device about itself, and any about the name of one.
constexpr const char* kCard = "device";
constexpr const char* kName = "name";
// In the card of a device that disconnected itself.
constexpr const char* kLeft = "left";
// How each form is written, in the order of DeviceForm.
constexpr const char* kForms[] = {"computer", "phone", "tablet"};
constexpr std::int64_t kBetweenCheckIns = 3600;
constexpr std::size_t kLongestName = 60;
constexpr int kAttempts = 5;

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
  return Sign(self, Signed(key, text)) + text;
}

bool IsSignedBy(const std::string& public_key, const VaultKey& key,
                std::string_view statement) {
  return IsSigned(public_key, Signed(key, statement.substr(crypto_sign_BYTES)),
                  statement.substr(0, crypto_sign_BYTES));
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

// The devices that somebody with the passphrase let in, and were not removed.
std::map<std::string, std::string> Ours(Remote& remote, const VaultKey& key) {
  const auto removed = RemovedFrom(key);
  std::map<std::string, std::string> ours;
  for (const auto& text : remote.Members()) {
    const auto member = ReadMembership(key.joining, key.vault_id, text);
    if (member && !removed.contains(member->id)) ours.emplace(member->id, text);
  }
  return ours;
}

// What the devices say, if it is well signed by one of ours. What is damaged is
// left out, and kinds of later versions too. Empty if the server does not keep
// records.
std::optional<Statements> Read(Remote& remote, const VaultKey& key,
                               const std::map<std::string, std::string>& ours) {
  const auto records = remote.ListRecords();
  if (!records) return std::nullopt;
  Statements valid;
  for (const auto& record : *records) {
    const auto blob = remote.GetRecord(record.id);
    if (!blob) continue;
    try {
      const auto text = Unseal(key, record.id, blob->data);
      if (text.size() < crypto_sign_BYTES) continue;
      auto body = Json::parse(text.substr(crypto_sign_BYTES));
      const auto kind = body.at("kind").get<std::string>();
      const auto about = body.at("about").get<std::string>();
      const auto by = body.at("by").get<std::string>();
      // Nobody gets there by counting, and one more has to fit.
      constexpr std::int64_t most = std::int64_t{1} << 53;
      const auto count = body.at("count").get<std::int64_t>();
      if (count < 0 || count > most) continue;
      static_cast<void>(body.at("name").get<std::string>());
      if (RecordId(key, kind, about) != record.id) continue;
      if (kind == kCard) {
        static_cast<void>(body.at("joined").get<std::int64_t>());
        static_cast<void>(body.at("seen").get<std::int64_t>());
        static_cast<void>(FormOf(body.at("form").get<std::string>()));
        if (Clean(body.at("system").get<std::string>()).empty()) continue;
        if (by != about) continue;
      } else if (kind != kName) {
        continue;
      }
      const auto signer = ours.find(by);
      if (signer == ours.end() ||
          !IsSignedBy(ReadMembership(key.joining, key.vault_id, signer->second)
                          .value()
                          .public_key,
                      key, text)) {
        continue;
      }
      valid.push_back({record.id, blob->revision, std::move(body)});
    } catch (const std::exception&) {
      continue;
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

// Keeps the vault where the folder has it, if it is connected.
// Held to change what a folder keeps of its connection, so that the list of
// devices, the settings and the synchronization lose nothing of each other.
std::mutex& ConfigMutex() {
  static std::mutex mutex;
  return mutex;
}

void Remember(const std::filesystem::path& root, const VaultKey& key) {
  const std::lock_guard lock(ConfigMutex());
  auto config = LoadConfig(root);
  if (!config || config->key.vault_id != key.vault_id) return;
  config->key = key;
  SaveConfig(root, *config);
}

// The revision of a record, whatever is in it.
std::int64_t RevisionOf(Remote& remote, const std::string& record) {
  const auto records = remote.ListRecords();
  for (const auto& known : records.value_or(std::vector<RemoteObject>())) {
    if (known.id == record) return known.revision;
  }
  return 0;
}

// Writes the card of this device, keeping since when it is here. Returns
// whether it could.
bool Announce(Remote& remote, const VaultKey& key, const Self& self,
              bool leaves = false) {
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
    Json card = {{"kind", kCard},
                 {"about", self.id},
                 {"count", count + 1},
                 {"name", Clean(CurrentPlaces().device_name)},
                 {"system", CurrentPlaces().device_system},
                 {"form", Text(CurrentPlaces().device_form)},
                 {"joined", joined},
                 {"seen", now}};
    if (leaves) card[kLeft] = true;
    if (remote.PutRecord(record, revision,
                         Seal(key, record, Write(self, key, card)))) {
      return true;
    }
  }
  return false;
}

// Only the device itself signs its card, so nobody else can say it.
bool SaysItLeft(const VaultKey& key, const Statements& statements,
                const std::string& id) {
  const auto* card = Find(statements, RecordId(key, kCard, id));
  return card != nullptr && card->body.contains(kLeft) &&
         card->body[kLeft] == true;
}

}  // namespace

void CheckIn(const std::filesystem::path& root, Remote& remote,
             const VaultKey& key) {
  if (!KeepsSecrets()) return;
  State state(root);
  const auto self = FindSelf(state, key.vault_id);
  if (!self) return;
  const auto now = Seconds(Clock::now());
  if (const auto before = state.Setting(kCheckedIn)) {
    const auto passed = now - std::strtoll(before->c_str(), nullptr, 10);
    if (passed >= 0 && passed < kBetweenCheckIns) return;
  }
  if (remote.ListRecords()) {
    Announce(remote, key, *self);
    auto latest = key;
    RemoveWhoLeft(root, remote, latest);
  }
  state.Set(kCheckedIn, std::to_string(now));
}

bool CatchUp(const std::filesystem::path& root, Remote& remote, VaultKey& key) {
  const auto changes = remote.Changes();
  if (!IsCurrent(key)) {
    throw Outdated(
        Tr("After this update, your passphrase is needed once to go on "
           "synchronizing"));
  }
  const auto shared = std::min(changes.size(), key.changes.size());
  if (!std::equal(changes.begin(),
                  changes.begin() + static_cast<std::ptrdiff_t>(shared),
                  key.changes.begin())) {
    throw std::runtime_error(
        Tr("Your always-on device returned a key that none of your devices "
           "made"));
  }
  // It was restored from a backup, and forgot who was removed.
  for (auto i = shared; i < key.changes.size(); ++i) {
    static_cast<void>(remote.PutChange(key.changes[i], false));
  }
  if (changes.size() <= key.changes.size()) return false;
  const auto self = FindSelf(State(root), key.vault_id);
  if (!self) {
    throw std::runtime_error(
        Tr("This device has no key for what is new. Connect it again"));
  }
  auto next = key;
  for (auto i = shared; i < changes.size(); ++i) {
    next = TakeChange(next, changes[i], *self);
  }
  if (next.later.back().empty()) {
    throw std::runtime_error(
        Tr("This device has no key for what is new. Connect it again"));
  }
  Remember(root, next);
  key = std::move(next);
  return true;
}

void LearnTheWay(const std::filesystem::path& root, Remote& remote) {
  // After this answer, which only the right one can give.
  const auto away = remote.WhereAway().value_or(Away{});
  const auto found = remote.FoundAt();
  const std::lock_guard lock(ConfigMutex());
  auto config = LoadConfig(root);
  if (!config || (config->server.away == away &&
                  (found.empty() || config->server.url == found))) {
    return;
  }
  config->server.away = away;
  if (!found.empty()) config->server.url = found;
  SaveConfig(root, *config);
}

void MoveServer(const std::filesystem::path& root, const std::string& url) {
  const std::lock_guard lock(ConfigMutex());
  auto config = LoadConfig(root).value();
  config.server.url = url;
  SaveConfig(root, config);
  // The next synchronization writes something, and then others find it.
  State(root).Drop(kCheckedIn);
}

VaultKey RemoveDevice(const std::filesystem::path& root, Remote& remote,
                      VaultKey key, std::string_view id) {
  const auto self = FindSelf(State(root), key.vault_id);
  if (!self) {
    throw std::runtime_error(
        Tr("Synchronize once first, so that the others know this device"));
  }
  if (self->id == id) {
    throw std::invalid_argument(Tr("Remove this device from another one"));
  }
  for (int attempt = 0; attempt < kAttempts; ++attempt) {
    CatchUp(root, remote, key);
    auto ours = Ours(remote, key);
    // Another device removed it already.
    if (ours.erase(std::string(id)) == 0) return key;
    ours[self->id] = key.membership;
    std::vector<std::string> staying;
    for (const auto& [each, membership] : ours) staying.push_back(membership);
    const auto change = MakeChange(key, *self, staying, id);
    auto next = TakeChange(key, change, *self);
    if (!remote.PutChange(change, true)) continue;
    // If it is not kept, the next contact brings it again.
    Remember(root, next);
    return next;
  }
  throw std::runtime_error(
      Tr("Your always-on device is busy; try again in a while"));
}

void LeaveDevices(const std::filesystem::path& root, Remote& remote,
                  const VaultKey& key) {
  auto latest = key;
  // The app may be doing it, and then once more is quick.
  for (int attempt = 0;; ++attempt) {
    try {
      static_cast<void>(Synchronize(root, remote, latest));
      break;
    } catch (const Busy&) {
      if (attempt == kAttempts * kAttempts) throw;
      std::this_thread::sleep_for(std::chrono::seconds(1));
    }
  }
  CatchUp(root, remote, latest);
  const auto self = FindSelf(State(root), key.vault_id);
  // Without an identity the others never knew it.
  if (self && remote.ListRecords() && !Announce(remote, latest, *self, true)) {
    throw std::runtime_error(
        Tr("Your always-on device is busy; try again in a while"));
  }
  Disconnect(root);
}

void RemoveWhoLeft(const std::filesystem::path& root, Remote& remote,
                   VaultKey& key) {
  const auto self = FindSelf(State(root), key.vault_id);
  if (!self) return;
  const auto ours = Ours(remote, key);
  const auto statements = Read(remote, key, ours);
  if (!statements) return;
  for (const auto& [id, membership] : ours) {
    if (id == self->id || !SaysItLeft(key, *statements, id)) continue;
    key = RemoveDevice(root, remote, key, id);
  }
}

std::string DepartureHelp(const std::filesystem::path& root) {
  auto help =
      Tr("Its notes stay here, and those of your other devices stay there, but "
         "changes no longer pass between them. You can connect it again "
         "whenever you want.");
  if (SharesItself(root)) {
    help += ' ' + Tr("The others get their changes from this computer, so they "
                     "stop too, until you connect them to another one.");
  }
  return help;
}

std::optional<std::vector<Device>> ListDevices(
    const std::filesystem::path& root, Remote& remote, const VaultKey& key) {
  const auto self = FindSelf(State(root), key.vault_id);
  if (remote.Changes().size() > key.changes.size()) {
    throw KeysChanged(Tr("A device was removed; synchronize again"));
  }
  const auto ours = Ours(remote, key);
  auto statements = Read(remote, key, ours);
  if (!statements) return std::nullopt;
  if (self && Find(*statements, RecordId(key, kCard, self->id)) == nullptr) {
    // The server was updated, or restored, since this device last told.
    Announce(remote, key, *self);
    statements = Read(remote, key, ours);
    if (!statements) return std::nullopt;
  }
  std::vector<Device> devices;
  // Everybody who has access, also who does not say anything about itself.
  for (const auto& [id, membership] : ours) {
    Device device;
    device.id = id;
    device.ours = self && self->id == id;
    if (const auto* card = Find(*statements, RecordId(key, kCard, id))) {
      const auto& body = card->body;
      device.joined = Time(body["joined"].get<std::int64_t>());
      device.seen = Time(body["seen"].get<std::int64_t>());
      device.name = Clean(body["name"].get<std::string>());
      device.system = Clean(body["system"].get<std::string>());
      device.form = FormOf(body["form"].get<std::string>());
    }
    if (const auto* named = Find(*statements, RecordId(key, kName, id))) {
      const auto name = Clean(named->body["name"].get<std::string>());
      if (!name.empty()) device.name = name;
    }
    if (device.name.empty()) device.name = Tr("Unnamed device");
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
  const auto self = FindSelf(State(root), key.vault_id);
  if (!self) {
    throw std::runtime_error(
        Tr("Synchronize once first, so that the others know this device"));
  }
  const std::string about(id);
  const auto record = RecordId(key, kName, about);
  for (int attempt = 0; attempt < kAttempts; ++attempt) {
    const auto ours = Ours(remote, key);
    const auto statements = Read(remote, key, ours);
    if (!statements || !ours.contains(about)) {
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
  throw std::runtime_error(
      Tr("Your always-on device is busy; try again in a while"));
}

std::string SeenLabel(const Device& device, Clock::time_point now) {
  if (device.ours) return Tr("This device");
  if (device.seen == Clock::time_point()) return Tr("Not seen yet");
  const auto hours =
      std::chrono::duration_cast<std::chrono::hours>(now - device.seen).count();
  // It tells once an hour, so less than two is as good as now.
  if (hours < 2) return Tr("In use lately");
  if (hours < 24) return Tr("Seen {0} h ago", hours);
  const auto days = static_cast<std::size_t>(hours / 24);
  return Trn(days, "Seen {0} day ago", "Seen {0} days ago");
}

std::string DeviceLabel(const Device& device, Clock::time_point now) {
  return (device.system.empty() ? "" : device.system + " · ") +
         SeenLabel(device, now);
}

namespace {

// That nothing answers, and since when the list is.
std::string UnreachableNote(const DeviceListState& state,
                            Clock::time_point now) {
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

}  // namespace

std::string DeviceListNote(const DeviceListState& state,
                           Clock::time_point now) {
  if (state.busy) return Tr("Looking for changes…");
  if (!state.unreachable) {
    if (!state.error.empty()) return state.error;
    return state.shared_by.empty()
               ? Tr("Up to date")
               : Tr("Up to date. The device at {0} shares your notes.",
                    state.shared_by);
  }
  const auto note = UnreachableNote(state, now);
  return state.shared_by.empty()
             ? note
             : note + ' ' + Tr("It was last at {0}.", state.shared_by);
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

std::string RemovalQuestion(const Device& device) {
  return Tr("Remove {0}?", device.name);
}

}  // namespace mandua::sync
