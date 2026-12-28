#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers.hpp>
#include <catch2/matchers/catch_matchers_exception.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include "mandua/files.h"
#include "mandua/sync/devices.h"
#include "mandua/sync/http.h"
#include "mandua/sync/joiner.h"
#include "mandua/sync/sync.h"

#include "sqlite.h"
#include "sync/changes.h"
#include "sync/crypto.h"
#include "sync/state.h"
#include "test_directory.h"
#include "test_server.h"

namespace {

namespace fs = std::filesystem;
namespace sql = mandua::sql;
namespace sync = mandua::sync;
using Catch::Matchers::ContainsSubstring;
using Catch::Matchers::MessageMatches;

constexpr sync::KdfCost kCheap{1, 8U << 10U};
constexpr const char* kPassphrase = "correct horse";

// A folder connected as people do it.
struct Folder {
  TemporaryDirectory directory;

  [[nodiscard]] fs::path Path() const { return directory.Path(); }

  // Returns the recovery key, if it is told.
  std::string Join(const std::string& code,
                   const std::string& secret = kPassphrase) const {
    sync::Joiner joiner(Path(), sync::ParseConnectionCode(code));
    auto recovery = joiner.HasVault() ? joiner.Unlock(secret, kCheap)
                                      : joiner.Create(secret, kCheap);
    joiner.Save();
    return recovery;
  }

  [[nodiscard]] sync::DeviceConfig Config() const {
    return sync::LoadConfig(Path()).value();
  }

  [[nodiscard]] std::unique_ptr<sync::Remote> Connect() const {
    return sync::Connect(Config().server);
  }

  sync::Report Sync() const {
    const auto config = Config();
    return sync::Synchronize(Path(), *sync::Connect(config.server), config.key);
  }

  [[nodiscard]] std::vector<sync::Device> List() const {
    const auto config = Config();
    return sync::ListDevices(Path(), *sync::Connect(config.server), config.key)
        .value();
  }

  [[nodiscard]] std::string Id() const {
    const auto list = List();
    REQUIRE(list.at(0).ours);
    return list[0].id;
  }

  void Remove(const std::string& id) const {
    const auto config = Config();
    sync::RemoveDevice(Path(), *sync::Connect(config.server), config.key, id);
  }

  void Write(const std::string& name, const std::string& text) const {
    mandua::WriteFileAtomically(Path() / name, text);
  }

  [[nodiscard]] std::string Read(const std::string& name) const {
    std::ifstream input(Path() / name, std::ios::binary);
    return {std::istreambuf_iterator<char>(input),
            std::istreambuf_iterator<char>()};
  }
};

// Three devices that know each other.
struct Three {
  TestServer server;
  Folder laptop;
  Folder phone;
  Folder tablet;

  Three() {
    laptop.Join(server.Code());
    laptop.Sync();
    phone.Join(sync::InviteDevice(laptop.Path()));
    phone.Sync();
    tablet.Join(sync::InviteDevice(laptop.Path()));
    tablet.Sync();
  }
};

// Fails at one request, before or after it reaches the server.
class Cut : public sync::Remote {
 public:
  Cut(sync::Remote& remote, bool after) : remote_(remote), after_(after) {}

  bool cut = true;

  std::optional<sync::VaultRecord> Vault() override { return remote_.Vault(); }
  bool CreateVault(const sync::VaultRecord& vault) override {
    return remote_.CreateVault(vault);
  }
  bool RenewVault(const sync::VaultRecord& vault) override {
    return Fail([&] {
      return remote_.RenewVault(vault);
    });
  }
  std::vector<std::string> Changes() override { return remote_.Changes(); }
  bool PutChange(std::string_view change) override {
    return Fail([&] {
      return remote_.PutChange(change);
    });
  }
  bool Join(std::string_view id, std::string_view credential) override {
    return remote_.Join(id, credential);
  }
  void Invite(std::string_view invitation) override {
    remote_.Invite(invitation);
  }
  std::vector<sync::RemoteObject> List() override { return remote_.List(); }
  std::optional<sync::Blob> Get(std::string_view id) override {
    return remote_.Get(id);
  }
  std::optional<std::int64_t> Put(std::string_view id, std::int64_t base,
                                  std::string_view data) override {
    return remote_.Put(id, base, data);
  }
  std::optional<std::vector<sync::RemoteObject>> ListRecords() override {
    return remote_.ListRecords();
  }
  std::optional<sync::Blob> GetRecord(std::string_view id) override {
    return remote_.GetRecord(id);
  }
  std::optional<std::int64_t> PutRecord(std::string_view id, std::int64_t base,
                                        std::string_view data) override {
    return remote_.PutRecord(id, base, data);
  }

 private:
  template <typename Request>
  bool Fail(Request request) {
    if (!cut) return request();
    cut = false;
    if (after_) request();
    throw sync::Unreachable("cut");
  }

  sync::Remote& remote_;
  bool after_;
};

}  // namespace

TEST_CASE("a removal that is cut happened or did not, and can be repeated") {
  const bool after = GENERATE(false, true);
  Three all;
  const auto phone = all.phone.Id();
  const auto remote = all.laptop.Connect();
  Cut cut(*remote, after);
  try {
    sync::RemoveDevice(all.laptop.Path(), cut, all.laptop.Config().key, phone);
  } catch (const sync::Unreachable&) {
    CHECK(all.server.store.Changes().size() == (after ? 1 : 0));
  }
  all.laptop.Write("a.md", "a");
  all.laptop.Sync();
  all.tablet.Sync();
  CHECK(all.tablet.Read("a.md") == "a");
  // Again, by somebody who does not know how that ended.
  sync::RemoveDevice(all.laptop.Path(), *remote, all.laptop.Config().key,
                     phone);
  CHECK(all.server.store.Changes().size() == 1);
  CHECK_THROWS_AS(all.phone.Sync(), sync::Removed);
  all.tablet.Sync();
}

TEST_CASE("a renewal that is cut never hides the new recovery key") {
  const bool after = GENERATE(false, true);
  TestServer server;
  const sync::VaultKey old{"0123", std::string(32, 'k')};
  const std::string salt(16, 's');
  const auto wrap = sync::LegacyWrap(old, kPassphrase, salt, kCheap);
  server.store.CreateVault(
      {old.vault_id, salt, kCheap.operations, kCheap.memory, wrap, wrap, {}});
  Cut cut(server.store, after);
  if (!after) {
    CHECK_THROWS_AS(sync::RenewVault(cut, old, kPassphrase, kCheap),
                    sync::Unreachable);
    CHECK(sync::UnlockVault(server.store, kPassphrase).key == old.key);
  }
  const auto renewed = sync::RenewVault(cut, old, kPassphrase, kCheap);
  CHECK(sync::UnlockVault(server.store, renewed.recovery_key).key == old.key);
}

TEST_CASE("a removed device gets nothing new, and the others go on") {
  Three all;
  all.laptop.Write("before.md", "before");
  all.laptop.Sync();
  all.phone.Sync();
  const auto stolen = all.phone.Config();
  const auto removed = all.phone.Id();

  all.laptop.Remove(removed);
  CHECK(all.laptop.List().size() == 2);
  CHECK_THROWS_MATCHES(all.phone.Sync(), sync::Removed,
                       MessageMatches(ContainsSubstring("was removed")));
  // Nothing was erased from it.
  CHECK(all.phone.Read("before.md") == "before");

  // Those that stay do nothing special.
  all.laptop.Write("after.md", "after");
  all.laptop.Sync();
  all.tablet.Sync();
  CHECK(all.tablet.Read("after.md") == "after");
  all.tablet.Write("reply.md", "reply");
  all.tablet.Sync();
  all.laptop.Sync();
  CHECK(all.laptop.Read("reply.md") == "reply");

  // Not even with all that the server has.
  int opened = 0;
  int closed = 0;
  for (const auto& object : all.server.store.List()) {
    const auto blob = all.server.store.Get(object.id).value();
    try {
      static_cast<void>(sync::Unseal(stolen.key, object.id, blob.data));
      ++opened;
    } catch (const std::exception&) {
      ++closed;
    }
  }
  CHECK(opened == 1);
  CHECK(closed == 2);
  for (const auto& change : all.server.store.Changes()) {
    CHECK_THROWS(sync::TakeChange(stolen.key, change,
                                  sync::FromSeed(std::string(32, 'x'))));
  }
}

TEST_CASE("a removed device can be authorized again, and nothing is lost") {
  Three all;
  all.laptop.Write("note.md", "one\ntwo\nthree\n");
  all.laptop.Sync();
  all.phone.Sync();
  const auto removed = all.phone.Id();
  all.laptop.Remove(removed);
  all.phone.Write("note.md", "one\ntwo\nthree on the phone\n");
  all.phone.Write("only there.md", "written while it was out");
  all.laptop.Write("note.md", "one on the laptop\ntwo\nthree\n");
  all.laptop.Sync();
  CHECK_THROWS(all.phone.Sync());

  all.phone.Join(sync::InviteDevice(all.tablet.Path()));
  all.phone.Sync();
  all.laptop.Sync();
  CHECK(all.laptop.Read("note.md") ==
        "one on the laptop\ntwo\nthree on the phone\n");
  CHECK(all.laptop.Read("only there.md") == "written while it was out");
  CHECK(all.laptop.List().size() == 3);
  CHECK(all.phone.Id() != removed);
}

TEST_CASE("any device removes another, also one that connected later") {
  Three all;
  all.laptop.Remove(all.phone.Id());
  Folder second;
  second.Join(sync::InviteDevice(all.tablet.Path()));
  second.Sync();
  second.Remove(all.laptop.Id());
  CHECK_THROWS_AS(all.laptop.Sync(), sync::Removed);
  second.Write("a.md", "a");
  second.Sync();
  all.tablet.Sync();
  CHECK(all.tablet.Read("a.md") == "a");
  CHECK(all.tablet.List().size() == 2);
  CHECK_THROWS_AS(second.Remove(second.Id()), std::invalid_argument);
}

TEST_CASE("a device that was away takes what one that it never met did") {
  Three all;
  all.laptop.Remove(all.phone.Id());
  all.tablet.Sync();
  Folder second;
  second.Join(sync::InviteDevice(all.laptop.Path()));
  second.Sync();
  second.Remove(all.laptop.Id());
  // Its card is written again every hour, with the key of then.
  sync::State(second.Path()).Drop("checked_in");
  second.Write("a.md", "a");
  second.Sync();
  all.tablet.Sync();
  CHECK(all.tablet.Read("a.md") == "a");
}

TEST_CASE("two removals at the same time leave everybody with the same keys") {
  Three all;
  const auto laptop = all.laptop.Id();
  const auto phone = all.phone.Id();
  const auto tablet = all.tablet.Config();
  // Both made from the same point; the second comes late.
  all.laptop.Remove(phone);
  CHECK_THROWS_AS(all.phone.Remove(laptop), sync::Removed);

  // Whoever stays starts again from the change that came first.
  sync::RemoveDevice(all.tablet.Path(), *sync::Connect(tablet.server),
                     tablet.key, phone);
  CHECK(all.server.store.Changes().size() == 1);
  sync::RemoveDevice(all.tablet.Path(), *sync::Connect(tablet.server),
                     tablet.key, laptop);
  CHECK(all.server.store.Changes().size() == 2);
  CHECK(all.tablet.List().size() == 1);
}

TEST_CASE("what is sealed with an earlier key is refused, and sent again") {
  Three all;
  const auto old = all.tablet.Config().key;
  all.laptop.Remove(all.phone.Id());
  const auto remote = all.tablet.Connect();
  const auto id = sync::ObjectId(old, "a.md");
  CHECK_THROWS_AS(remote->Put(id, 0, sync::Seal(old, id, "x")),
                  sync::KeysChanged);
  all.tablet.Write("a.md", "a");
  // Its caller still has the old key.
  CHECK(sync::Synchronize(all.tablet.Path(), *remote, old).uploaded.size() ==
        1);
  CHECK(sync::KeyNumber(all.tablet.Config().key) == 2);
}

TEST_CASE("a change that no device made is refused") {
  Three all;
  const auto before = all.tablet.Config().key;
  const auto phone = all.phone.Id();
  all.laptop.Remove(phone);
  const auto good = all.server.store.Changes().at(0);
  const auto self = sync::FromSeed(std::string(32, 's'));

  SECTION("altered") {
    for (std::size_t at = 0; at < good.size(); at += 97) {
      auto change = good;
      change[at] = change[at] == '0' ? '1' : '0';
      if (change == good) continue;
      CHECK_THROWS(sync::TakeChange(before, change, self));
      // The second line proves what a removed device may not know.
      const bool second =
          at > good.find('\n') && at < good.find('\n', good.find('\n') + 1);
      CHECK(sync::TellsRemoval(before, change, phone) == second);
    }
  }
  SECTION("repeated, or out of order") {
    const auto after = all.laptop.Config().key;
    CHECK_THROWS(sync::TakeChange(after, good, self));
  }
  SECTION("by a server, which knows only the public halves") {
    auto forged = before;
    forged.key = std::string(32, 'f');
    const auto change =
        sync::MakeChange(forged, self, {{self.id, self.public_key}}, phone);
    CHECK_THROWS(sync::TakeChange(before, change, self));
  }
  SECTION("by a device that was removed, which knows everything before") {
    auto stolen = all.phone.Config().key;
    const auto now = all.laptop.Config().key;
    stolen.changes = now.changes;
    stolen.later = {std::string(32, 'g')};
    const auto change = sync::MakeChange(
        stolen, self, {{self.id, self.public_key}}, all.laptop.Id());
    CHECK_THROWS(sync::TakeChange(now, change, self));
  }
  SECTION("in the name of another one") {
    auto other = self;
    other.id = all.laptop.Id();
    const auto change =
        sync::MakeChange(before, other, {{other.id, self.public_key}}, phone);
    CHECK_THROWS(sync::TakeChange(before, change, self));
  }
  CHECK(sync::TellsRemoval(before, good, phone));
  CHECK_FALSE(sync::TellsRemoval(before, good, self.id));
}

TEST_CASE("the passphrase and the recovery key open the vault after removals") {
  TestServer server;
  Folder laptop;
  const auto recovery = laptop.Join(server.Code());
  REQUIRE_FALSE(recovery.empty());
  for (int i = 0; i < 3; ++i) {
    Folder other;
    other.Join(sync::InviteDevice(laptop.Path()));
    laptop.Remove(other.Id());
  }
  laptop.Write("a.md", "a");
  laptop.Sync();
  for (const auto& secret : {std::string(kPassphrase), recovery}) {
    Folder next;
    CHECK(next.Join(sync::InviteDevice(laptop.Path()), secret).empty());
    next.Sync();
    CHECK(next.Read("a.md") == "a");
  }
}

TEST_CASE("an invitation connects one device") {
  TestServer server;
  Folder laptop;
  laptop.Join(server.Code());
  const auto code = sync::InviteDevice(laptop.Path());
  Folder first;
  Folder second;
  first.Join(code);
  CHECK_THROWS_MATCHES(second.Join(code), std::runtime_error,
                       MessageMatches(ContainsSubstring("lasts a day")));
  CHECK_FALSE(sync::LoadConfig(second.Path()));

  SECTION("and none after a removal") {
    const auto unused = sync::InviteDevice(first.Path());
    laptop.Remove(first.Id());
    CHECK_THROWS(second.Join(unused));
  }
  SECTION("nor after a day") {
    const auto unused = sync::InviteDevice(laptop.Path());
    const auto database = sql::Open(server.directory.Path() / "server.sqlite");
    sql::Execute(database.get(),
                 "UPDATE invitations SET expires = expires - 86400");
    CHECK_THROWS(second.Join(unused));
  }
  SECTION("and it reads no notes by itself") {
    auto access = sync::ParseConnectionCode(sync::InviteDevice(laptop.Path()));
    const auto remote = sync::Connect(access);
    CHECK(remote->Vault());
    CHECK_THROWS(remote->List());
    CHECK_THROWS(remote->ListRecords());
    CHECK_THROWS(remote->Put(std::string(64, 'a'), 0, "x"));
    CHECK_THROWS(remote->Invite(sync::NewInvitation()));
    CHECK_THROWS(remote->PutChange("x"));
  }
  SECTION("and may be repeated if the answer was missed") {
    const auto invitation = sync::NewInvitation();
    server.store.Invite(invitation);
    const std::string credential(64, 'c');
    CHECK(server.store.Redeem(invitation, "x", credential) == true);
    CHECK(server.store.Redeem(invitation, "x", credential) == true);
    CHECK_FALSE(server.store.Redeem(invitation, "y", credential));
  }
}

TEST_CASE("a server restored from a backup learns again who was removed") {
  Three all;
  const auto phone = all.phone.Id();
  // As it was before.
  const TemporaryDirectory before;
  const auto database = all.server.directory.Path() / "server.sqlite";
  const auto copy = before.Path() / "copy.sqlite";
  {
    const auto open = sql::Open(database);
    sql::Execute(open.get(), ("VACUUM INTO '" + copy.string() + "'").c_str());
  }
  all.laptop.Remove(phone);

  sync::ServerStore restored(copy);
  REQUIRE(restored.Changes().empty());
  auto key = all.laptop.Config().key;
  CHECK_FALSE(sync::CatchUp(all.laptop.Path(), restored, key));
  CHECK(restored.Changes().size() == 1);
  CHECK(restored.Recognize(all.phone.Config().server.token).guest ==
        sync::ServerStore::Guest::kRemoved);
  CHECK(restored.Recognize(all.tablet.Config().server.token).guest ==
        sync::ServerStore::Guest::kDevice);
}

TEST_CASE("a code made by a device tells if the server hides a removal") {
  Three all;
  all.laptop.Remove(all.phone.Id());
  const auto code = sync::InviteDevice(all.laptop.Path());
  const auto database =
      sql::Open(all.server.directory.Path() / "server.sqlite");
  sql::Execute(database.get(), "DELETE FROM changes");
  Folder next;
  CHECK_THROWS_MATCHES(
      next.Join(code), std::runtime_error,
      MessageMatches(ContainsSubstring("device that was removed")));
}

TEST_CASE("a vault of the earlier form keeps its notes and gets a lock") {
  TestServer server;
  Folder laptop;
  // As version 0.1.0 left them: one key, wrapped as it is, and no numbers.
  sync::VaultKey old{"0123", std::string(32, 'k')};
  const std::string salt(16, 's');
  const auto wrap = sync::LegacyWrap(old, kPassphrase, salt, kCheap);
  server.store.CreateVault(
      {old.vault_id, salt, kCheap.operations, kCheap.memory, wrap, wrap, {}});
  // The column is added with a text by default, and written as bytes.
  const bool added = GENERATE(false, true);
  if (added) {
    const auto database = sql::Open(server.directory.Path() / "server.sqlite");
    sql::Execute(database.get(), "UPDATE vault SET lock = ''");
  }
  const auto id = sync::ObjectId(old, "old.md");
  const std::string payload =
      std::string({'\1', '\0', '\0', '\0', '\0', '\6'}) + "old.md" + "kept";
  server.store.Put(id, 0, sync::LegacySeal(old, id, payload));

  CHECK_THROWS(laptop.Join(server.Code(), "wrong horse"));
  const auto recovery = laptop.Join(server.Code());
  CHECK_FALSE(recovery.empty());
  laptop.Sync();
  CHECK(laptop.Read("old.md") == "kept");

  // Those that come next find it in the new form.
  Folder phone;
  CHECK(phone.Join(sync::InviteDevice(laptop.Path())).empty());
  phone.Sync();
  Folder tablet;
  CHECK(tablet.Join(sync::InviteDevice(laptop.Path()), recovery).empty());
  laptop.Remove(phone.Id());
  tablet.Sync();
  CHECK(tablet.Read("old.md") == "kept");
}
