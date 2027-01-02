#include "mandua/sync/devices.h"

#include <chrono>
#include <condition_variable>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "mandua/about.h"
#include "mandua/files.h"
#include "mandua/places.h"
#include "mandua/sync/http.h"
#include "mandua/sync/joiner.h"
#include "mandua/sync/sync.h"

#include "known_server.h"
#include "sync/kept_devices.h"
#include "sync/state.h"
#include "test_directory.h"

namespace {

namespace fs = std::filesystem;
using mandua::sync::Device;
using mandua::sync::ListDevices;
using mandua::sync::SeenLabel;
using std::chrono::hours;
using std::chrono::system_clock;

// Kept by State, and shown before the first answer.
std::vector<Device> Kept(const fs::path& root,
                         const mandua::sync::VaultKey& key) {
  return mandua::sync::KeptDevices(root, key).devices;
}

void CallThisComputer(const std::string& name) {
  auto places = mandua::CurrentPlaces();
  places.device_name = name;
  mandua::SetPlaces(places);
}

// A new vault, which any number of folders share.
struct Vault {
  Vault() {
    remote = mandua::sync::Connect(server.Access());
    key =
        mandua::sync::CreateVault(*remote, "correct horse", {1, 8U << 10U}).key;
  }

  // Synchronizes a folder of a computer.
  void Sync(const TemporaryDirectory& folder, const std::string& computer) {
    CallThisComputer(computer);
    if (!mandua::sync::LoadConfig(folder.Path())) {
      mandua::sync::Joiner joiner(
          folder.Path(), mandua::sync::ParseConnectionCode(server.Code()));
      joiner.Unlock("correct horse");
      joiner.Save();
    }
    mandua::sync::Synchronize(folder.Path(), *remote, key);
  }

  std::vector<Device> List(const TemporaryDirectory& folder) {
    return ListDevices(folder.Path(), *remote, key).value();
  }

  KnownServer server;
  std::unique_ptr<mandua::sync::Remote> remote;
  mandua::sync::VaultKey key;
};

std::vector<std::string> Names(const std::vector<Device>& devices) {
  std::vector<std::string> names;
  for (const auto& device : devices) names.push_back(device.name);
  return names;
}

}  // namespace

TEST_CASE("devices that synchronize know each other") {
  Vault vault;
  const TemporaryDirectory laptop;
  const TemporaryDirectory phone;
  vault.Sync(laptop, "laptop");
  vault.Sync(phone, "phone");

  const auto seen = vault.List(laptop);
  REQUIRE(Names(seen) == std::vector<std::string>{"laptop", "phone"});
  CHECK(seen[0].ours);
  CHECK_FALSE(seen[1].ours);
  CHECK(seen[0].id != seen[1].id);
  CHECK(system_clock::now() - seen[1].seen < hours(1));
  CHECK(Names(vault.List(phone)) ==
        std::vector<std::string>{"phone", "laptop"});
}

TEST_CASE("a device is the same after synchronizing and connecting again") {
  Vault vault;
  const TemporaryDirectory folder;
  vault.Sync(folder, "laptop");
  const auto before = vault.List(folder);
  vault.Sync(folder, "laptop");
  mandua::sync::SaveConfig(folder.Path(), {vault.server.Access(), vault.key});
  vault.Sync(folder, "laptop");
  const auto after = vault.List(folder);
  REQUIRE(after.size() == 1);
  CHECK(after[0].id == before[0].id);
}

TEST_CASE("telling that a device is there wakes nobody and is rare") {
  Vault vault;
  const TemporaryDirectory folder;
  mandua::WriteFileAtomically(folder.Path() / "a.md", "a");
  vault.Sync(folder, "laptop");
  const auto objects = vault.remote->List();
  const auto records = vault.remote->ListRecords().value();
  REQUIRE(objects.size() == 1);
  REQUIRE(records.size() == 1);
  vault.Sync(folder, "laptop");
  CHECK(vault.remote->List()[0].revision == objects[0].revision);
  CHECK(vault.remote->ListRecords()->at(0).revision == records[0].revision);

  // An hour later it tells again, and is here since the same time.
  const auto before = vault.List(folder);
  mandua::sync::State(folder.Path()).Set("checked_in", "1000");
  vault.Sync(folder, "laptop");
  CHECK(vault.remote->ListRecords()->at(0).revision > records[0].revision);
  CHECK(vault.List(folder)[0].joined == before[0].joined);
}

TEST_CASE("any device can name another") {
  Vault vault;
  const TemporaryDirectory laptop;
  const TemporaryDirectory phone;
  vault.Sync(laptop, "laptop");
  vault.Sync(phone, "SM-G991B");
  const auto id = vault.List(phone)[0].id;
  const auto rename = [&](const TemporaryDirectory& from,
                          const std::string& name) {
    mandua::sync::RenameDevice(from.Path(), *vault.remote, vault.key, id, name);
  };
  rename(laptop, "  My phone\n");
  CHECK(vault.List(phone)[0].name == "My phone");
  rename(phone, "Teléfono");
  CHECK(vault.List(laptop)[1].name == "Teléfono");
  // The name of the system does not come back.
  mandua::sync::State(phone.Path()).Set("checked_in", "1000");
  vault.Sync(phone, "SM-G991B");
  CHECK(vault.List(laptop)[1].name == "Teléfono");

  CHECK_THROWS_AS(rename(laptop, " \t"), std::invalid_argument);
  CHECK_THROWS(mandua::sync::RenameDevice(laptop.Path(), *vault.remote,
                                          vault.key, "nobody", "x"));
  const TemporaryDirectory stranger;
  fs::create_directories(stranger.Path() / ".mandua");
  CHECK_THROWS(rename(stranger, "x"));
  CHECK(vault.List(laptop)[1].name == "Teléfono");
}

TEST_CASE("names of devices cannot disturb a terminal, and are never cut") {
  Vault vault;
  const TemporaryDirectory folder;
  vault.Sync(folder, "\x1b[2Jevil\xc2\x9b");
  CHECK(vault.List(folder)[0].name == "[2Jevil");
  std::string longest;
  for (int i = 0; i < 100; ++i) longest += "ñ";
  mandua::sync::RenameDevice(folder.Path(), *vault.remote, vault.key,
                             vault.List(folder)[0].id, longest);
  CHECK(vault.List(folder)[0].name == longest.substr(0, 120));
}

TEST_CASE("a device without a name still has something to show") {
  Vault vault;
  const TemporaryDirectory folder;
  vault.Sync(folder, "");
  CHECK(vault.List(folder)[0].name == "Unnamed device");
}

TEST_CASE("a server cannot make up, change or swap devices") {
  Vault vault;
  const TemporaryDirectory laptop;
  const TemporaryDirectory phone;
  vault.Sync(laptop, "laptop");
  vault.Sync(phone, "phone");
  const auto records = vault.remote->ListRecords().value();
  REQUIRE(records.size() == 2);
  const auto first = vault.remote->GetRecord(records[0].id).value();
  const auto second = vault.remote->GetRecord(records[1].id).value();
  // It has no names in sight.
  CHECK(first.data.find("laptop") == std::string::npos);
  CHECK(first.data.find("phone") == std::string::npos);

  SECTION("changed") {
    auto data = second.data;
    data.back() = static_cast<char>(data.back() ^ 1);
    REQUIRE(vault.remote->PutRecord(records[1].id, second.revision, data));
    const auto seen = vault.List(laptop);
    REQUIRE(seen.size() == 2);
    // Which of both it was depends on their identifiers.
    CHECK(seen[0].name == "laptop");
    CHECK((seen[1].name == "phone" || seen[1].name == "Unnamed device"));
  }
  SECTION("swapped") {
    REQUIRE(
        vault.remote->PutRecord(records[1].id, second.revision, first.data));
    const auto seen = vault.List(laptop);
    REQUIRE(seen.size() == 2);
    // Which of both it was depends on their identifiers.
    CHECK(seen[0].name == "laptop");
    CHECK((seen[1].name == "phone" || seen[1].name == "Unnamed device"));
  }
}

TEST_CASE("what is not signed by its device is not believed") {
  Vault vault;
  const TemporaryDirectory laptop;
  const TemporaryDirectory phone;
  vault.Sync(laptop, "laptop");
  vault.Sync(phone, "phone");
  // Somebody with the key of the vault, but not with that of the device.
  const auto records = vault.remote->ListRecords().value();
  for (const auto& record : records) {
    const auto blob = vault.remote->GetRecord(record.id).value();
    auto text = mandua::sync::Unseal(vault.key, record.id, blob.data);
    const auto at = text.find("\"phone\"");
    if (at == std::string::npos) continue;
    text.replace(at, 7, "\"other\"");
    REQUIRE(vault.remote->PutRecord(
        record.id, blob.revision,
        mandua::sync::Seal(vault.key, record.id, text)));
  }
  CHECK(Names(vault.List(laptop)) ==
        std::vector<std::string>{"laptop", "Unnamed device"});
}

TEST_CASE("a device that lost its key goes on until another is removed") {
  Vault vault;
  const TemporaryDirectory folder;
  const TemporaryDirectory other;
  vault.Sync(folder, "laptop");
  vault.Sync(other, "phone");
  // Its state is not of this computer any more.
  mandua::sync::State(folder.Path()).Drop("device");
  mandua::WriteFileAtomically(folder.Path() / "a.md", "a");
  vault.Sync(folder, "laptop");
  const auto now = vault.List(folder);
  REQUIRE(now.size() == 2);
  CHECK_THROWS(mandua::sync::RemoveDevice(folder.Path(), *vault.remote,
                                          vault.key, now[1].id));
}

TEST_CASE("the key of a device is only for its user, and outside the folder") {
  Vault vault;
  const TemporaryDirectory folder;
  vault.Sync(folder, "laptop");
  const auto keys = mandua::CurrentPlaces().state / "devices";
  int files = 0;
  for (const auto& entry : fs::directory_iterator(keys)) {
    ++files;
    CHECK(IsPrivate(entry.path()));
  }
  CHECK(files == 1);
}

TEST_CASE("without a place for secrets a folder synchronizes unlisted") {
  Vault vault;
  const TemporaryDirectory folder;
  mandua::WriteFileAtomically(folder.Path() / "a.md", "a");
  auto places = mandua::CurrentPlaces();
  places.keeps_state = false;
  mandua::SetPlaces(places);
  // By variables, as in a container.
  mandua::sync::Synchronize(folder.Path(), *vault.remote, vault.key);
  CHECK(vault.remote->List().size() == 1);
  CHECK(vault.List(folder).empty());
}

TEST_CASE("a server refuses a record that is too large") {
  Vault vault;
  const std::string id(64, 'a');
  CHECK_THROWS(vault.remote->PutRecord(
      id, 0, std::string(mandua::sync::kMaxRecordBytes + 1, 'x')));
  CHECK(vault.remote->PutRecord(
      id, 0, std::string(mandua::sync::kMaxRecordBytes, 'x')));
  CHECK_FALSE(vault.remote->PutRecord(id, 0, "late"));
}

TEST_CASE("devices tell when they were seen") {
  const auto now = system_clock::now();
  const auto said = [now](system_clock::duration ago) {
    Device device;
    device.seen = now - ago;
    return SeenLabel(device, now);
  };
  CHECK(said(hours(1)) == "In use lately");
  CHECK(said(hours(-5)) == "In use lately");
  CHECK(said(hours(3)) == "Seen 3 h ago");
  CHECK(said(hours(30)) == "Seen 1 day ago");
  CHECK(said(hours(24 * 9)) == "Seen 9 days ago");
  Device ours;
  ours.system = "Linux";
  ours.ours = true;
  CHECK(SeenLabel(ours, now) == "This device");
  CHECK(mandua::sync::DeviceLabel(ours, now) == "Linux · This device");
}

TEST_CASE("devices say what they are") {
  Vault vault;
  const TemporaryDirectory laptop;
  const TemporaryDirectory tablet;
  const auto before = mandua::CurrentPlaces();
  vault.Sync(laptop, "laptop");
  auto places = before;
  places.device_system = "Android\n";
  places.device_form = mandua::DeviceForm::kTablet;
  mandua::SetPlaces(places);
  vault.Sync(tablet, "SM-X200");
  mandua::SetPlaces(before);

  const auto devices = vault.List(laptop);
  REQUIRE(devices.size() == 2);
#ifndef _WIN32
  CHECK(devices[0].system == "Linux");
#endif
  CHECK(devices[0].form == mandua::DeviceForm::kComputer);
  CHECK(devices[1].system == "Android");
  CHECK(devices[1].form == mandua::DeviceForm::kTablet);
}

TEST_CASE("the last known devices are there before an answer") {
  Vault vault;
  const TemporaryDirectory folder;
  CallThisComputer("laptop");
  // Before the first answer there is this one.
  auto kept = Kept(folder.Path(), vault.key);
  REQUIRE(Names(kept) == std::vector<std::string>{"laptop"});
  CHECK(kept[0].ours);
  CHECK_FALSE(mandua::sync::KeptDevices(folder.Path(), vault.key).known);

  const TemporaryDirectory phone;
  vault.Sync(phone, "phone");
  vault.Sync(folder, "laptop");
  const auto listed = vault.List(folder);
  const auto now = system_clock::now();
  mandua::sync::KeepDevices(folder.Path(), vault.key, listed, now);
  kept = Kept(folder.Path(), vault.key);
  REQUIRE(Names(kept) == std::vector<std::string>{"laptop", "phone"});
  CHECK(kept[1].id == listed[1].id);
  CHECK(kept[1].seen == listed[1].seen);
  CHECK(mandua::sync::KeptDevices(folder.Path(), vault.key).known);

  // Not those of another vault, nor what cannot be read.
  auto other = vault.key;
  other.vault_id = "another";
  CHECK(Kept(folder.Path(), other).size() == 1);
  mandua::sync::State(folder.Path()).Set("devices", "{\"known\": 3}");
  CHECK(Kept(folder.Path(), vault.key).size() == 1);
}

TEST_CASE("a list of devices says how it is") {
  using mandua::sync::DeviceListNote;
  const auto now = system_clock::now();
  mandua::sync::DeviceListState state;
  CHECK(DeviceListNote(state, now) == "Up to date");
  state.shared_by = "192.0.2.50";
  CHECK(DeviceListNote(state, now) ==
        "Up to date. The device at 192.0.2.50 shares your notes.");
  state.unreachable = true;
  CHECK(DeviceListNote(state, now)
            .ends_with("when it can. It was last at 192.0.2.50."));
  state.unreachable = false;
  state.shared_by.clear();
  state.busy = true;
  CHECK(DeviceListNote(state, now) == "Looking for changes…");
  state.busy = false;
  state.error = "Give it a name";
  CHECK(DeviceListNote(state, now) == "Give it a name");
  state.error.clear();
  state.unreachable = true;
  CHECK(DeviceListNote(state, now) ==
        "Your always-on device cannot be reached. The others will appear when "
        "it can.");
  state.known = now;
  CHECK(DeviceListNote(state, now).find("This is the list from ") !=
        std::string::npos);
  state.known = now - hours(72);
  CHECK(DeviceListNote(state, now).find("This is the list of ") !=
        std::string::npos);
}

TEST_CASE("an interface gets the devices without waiting") {
  Vault vault;
  const TemporaryDirectory folder;
  vault.Sync(folder, "laptop");
  std::mutex mutex;
  std::condition_variable told;
  int answers = 0;
  mandua::sync::DeviceList list(folder.Path(), [&] {
    const std::lock_guard lock(mutex);
    ++answers;
    told.notify_all();
  });
  const auto wait = [&](int number) {
    std::unique_lock lock(mutex);
    return told.wait_for(lock, std::chrono::seconds(10), [&] {
      return answers >= number;
    });
  };
  REQUIRE(wait(1));
  auto state = list.State();
  REQUIRE(state.devices.size() == 1);
  CHECK(state.error.empty());
  CHECK(state.current);
  list.Rename(state.devices[0].id, "Desk");
  REQUIRE(wait(2));
  CHECK(list.State().devices[0].name == "Desk");
  list.Rename(state.devices[0].id, "");
  REQUIRE(wait(3));
  state = list.State();
  CHECK(state.error == "Give it a name");
  CHECK(state.devices[0].name == "Desk");
  vault.server.Stop();
  list.Refresh();
  REQUIRE(wait(4));
  state = list.State();
  CHECK(state.unreachable);
  CHECK(state.error.empty());
  CHECK(state.devices.size() == 1);

  // The next time they are there at once, but cannot be named.
  const mandua::sync::DeviceList again(folder.Path());
  state = again.State();
  CHECK(Names(state.devices) == std::vector<std::string>{"Desk"});
  CHECK(state.known);
  CHECK_FALSE(state.current);
}

TEST_CASE("the list tells whether the always-on device is older", "[sync]") {
  const auto asked = [](const std::string& build) {
    TestServer server;
    server.http.TellBuild(build);
    const TemporaryDirectory folder;
    server.Connect(folder.Path(), "correct horse");
    const mandua::sync::DeviceList list(folder.Path());
    const auto until =
        std::chrono::steady_clock::now() + std::chrono::seconds(20);
    while (list.State().busy) {
      REQUIRE(std::chrono::steady_clock::now() < until);
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    CHECK(list.State().error.empty());
    CHECK(list.State().shared_by == "127.0.0.1");
    return list.State().outdated;
  };
  CHECK(asked("0.0.1 1"));
  CHECK_FALSE(asked(mandua::BuildStamp()));
  // One that the app does not update.
  CHECK_FALSE(asked(""));
}

TEST_CASE("a device that disconnects itself keeps its notes", "[sync]") {
  Vault vault;
  const TemporaryDirectory laptop;
  const TemporaryDirectory phone;
  std::ofstream(laptop.Path() / "Plan.md") << "one\n";
  vault.Sync(laptop, "laptop");
  vault.Sync(phone, "phone");
  // Not sent yet.
  std::ofstream(phone.Path() / "Late.md") << "two\n";
  const auto secret = mandua::sync::LoadConfig(phone.Path())->server.token;
  const auto wait = [](const mandua::sync::DeviceList& list) {
    const auto until =
        std::chrono::steady_clock::now() + std::chrono::seconds(20);
    while (list.State().busy) {
      REQUIRE(std::chrono::steady_clock::now() < until);
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return list.State();
  };

  SECTION("and the others see that it left") {
    mandua::sync::DeviceList list(phone.Path());
    wait(list);
    list.Leave(false);
    const auto state = wait(list);
    INFO(state.error);
    CHECK(state.left);
    CHECK_FALSE(state.cannot_leave);
    // Whoever looks takes it out, and then it is refused.
    mandua::sync::DeviceList others(laptop.Path());
    CHECK(Names(wait(others).devices) == std::vector<std::string>{"laptop"});
    CHECK(vault.server.store.Recognize(secret).guest ==
          mandua::sync::ServerStore::Guest::kRemoved);
    const auto config = mandua::sync::LoadConfig(laptop.Path()).value();
    CHECK(config.key.changes.size() == 1);
    mandua::sync::Synchronize(
        laptop.Path(), *mandua::sync::Connect(config.server), config.key);
    CHECK(std::filesystem::exists(laptop.Path() / "Late.md"));
  }
  SECTION("also if the others cannot be told") {
    vault.server.Stop();
    mandua::sync::DeviceList list(phone.Path());
    wait(list);
    list.Leave(false);
    auto state = wait(list);
    CHECK(state.cannot_leave);
    CHECK_FALSE(state.left);
    CHECK(mandua::sync::LoadConfig(phone.Path()));
    list.Leave(true);
    state = wait(list);
    CHECK(state.left);
  }
  CHECK_FALSE(mandua::sync::LoadConfig(phone.Path()));
  CHECK(mandua::sync::MustConnect(phone.Path()));
  CHECK(std::filesystem::exists(phone.Path() / "Plan.md"));
  CHECK(std::filesystem::exists(phone.Path() / "Late.md"));
  // Nothing that opens anything stays.
  const auto& state = mandua::CurrentPlaces().state;
  for (const auto& entry :
       std::filesystem::recursive_directory_iterator(state)) {
    if (!entry.is_regular_file()) continue;
    std::ifstream file(entry.path(), std::ios::binary);
    const std::string text{std::istreambuf_iterator<char>(file), {}};
    CHECK(text.find(secret) == std::string::npos);
  }
}

TEST_CASE("a device that left can be connected again", "[sync]") {
  Vault vault;
  const TemporaryDirectory laptop;
  const TemporaryDirectory phone;
  vault.Sync(laptop, "laptop");
  vault.Sync(phone, "phone");
  {
    const auto config = mandua::sync::LoadConfig(phone.Path()).value();
    LeaveDevices(phone.Path(), *mandua::sync::Connect(config.server),
                 config.key);
  }
  std::ofstream(phone.Path() / "Apart.md") << "alone\n";
  {
    auto config = mandua::sync::LoadConfig(laptop.Path()).value();
    RemoveWhoLeft(laptop.Path(), *mandua::sync::Connect(config.server),
                  config.key);
  }
  vault.server.Connect(phone.Path(), "correct horse");
  for (const auto* folder : {&phone, &laptop}) {
    const auto config = mandua::sync::LoadConfig(folder->Path()).value();
    mandua::sync::Synchronize(
        folder->Path(), *mandua::sync::Connect(config.server), config.key);
  }
  CHECK(std::filesystem::exists(laptop.Path() / "Apart.md"));
  const auto config = mandua::sync::LoadConfig(laptop.Path()).value();
  CHECK(ListDevices(laptop.Path(), *mandua::sync::Connect(config.server),
                    config.key)
            ->size() == 2);
}
