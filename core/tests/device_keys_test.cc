#include <sodium.h>

#include <algorithm>
#include <chrono>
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
#include <nlohmann/json.hpp>

#include "mandua/files.h"
#include "mandua/sync/data_directory.h"
#include "mandua/sync/devices.h"
#include "mandua/sync/http.h"
#include "mandua/sync/joiner.h"
#include "mandua/sync/setup.h"
#include "mandua/sync/status.h"
#include "mandua/sync/sync.h"
#include "mandua/trash.h"

#include "known_server.h"
#include "passing_remote.h"
#include "sqlite.h"
#include "sync/changes.h"
#include "sync/crypto.h"
#include "sync/membership.h"
#include "sync/self.h"
#include "sync/state.h"
#include "test_directory.h"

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
    std::string recovery;
    if (joiner.HasVault()) {
      joiner.Unlock(secret);
    } else {
      recovery = joiner.Create(secret, kCheap);
    }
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

// What the passphrase opens in a vault of versions 0.1.0 and 0.1.1.
const std::string kEarlierSecret(32, 's');
const std::string kEarlierRecovery(32, 'r');

// The lock of then, with X25519 alone.
std::string EarlierLock() {
  std::string lock(crypto_box_PUBLICKEYBYTES, '\0');
  REQUIRE(crypto_scalarmult_base(sync::Bytes(lock),
                                 sync::Bytes(kEarlierSecret)) == 0);
  return lock;
}

void CreateEarlierVault(sync::ServerStore& store) {
  sync::VaultRecord record;
  record.id = "0123456789abcdef";
  record.salt = std::string(crypto_pwhash_SALTBYTES, 't');
  record.operations = kCheap.operations;
  record.memory = kCheap.memory;
  record.lock = EarlierLock();
  record.joining = sync::JoiningKey(kEarlierSecret).public_key;
  std::string key(32, '\0');
  REQUIRE(crypto_pwhash(sync::Bytes(key), key.size(), kPassphrase,
                        std::string(kPassphrase).size(),
                        sync::Bytes(record.salt), record.operations,
                        static_cast<std::size_t>(record.memory),
                        crypto_pwhash_ALG_ARGON2ID13) == 0);
  const auto associated = "vault:" + record.id + ":" + sync::Hex(record.lock);
  const auto secrets = kEarlierSecret + std::string(32, 'v');
  record.passphrase_wrap = sync::Enclose(key, associated, secrets);
  record.recovery_wrap =
      sync::Enclose(sync::Hash(kEarlierRecovery, {}), associated, secrets);
  REQUIRE(store.CreateVault(record));
}

// Three devices that know each other.
struct Three {
  TestServer server;
  Folder laptop;
  Folder phone;
  Folder tablet;

  explicit Three(bool earlier = false) {
    if (earlier) CreateEarlierVault(server.store);
    laptop.Join(server.Code());
    laptop.Sync();
    phone.Join(sync::InviteDevice(laptop.Path()));
    phone.Sync();
    tablet.Join(sync::InviteDevice(laptop.Path()));
    tablet.Sync();
  }
};

// Fails at one request, before or after it reaches the server.
class Cut : public PassingRemote {
 public:
  Cut(sync::Remote& remote, bool after)
      : PassingRemote(remote), after_(after) {}

  bool PutChange(std::string_view change, bool all) override {
    if (!cut_) return remote_.PutChange(change, all);
    cut_ = false;
    if (after_) remote_.PutChange(change, all);
    throw sync::Unreachable("cut");
  }

 private:
  bool cut_ = true;
  bool after_;
};

// What a device seals about itself or others, whatever it says.
void PutRecord(const Folder& from, const std::string& kind,
               const std::string& about, const std::string& sealed) {
  const auto remote = from.Connect();
  const auto key = from.Config().key;
  const auto id = sync::ObjectId(
      key, std::string(1, '\0') + kind + std::string(1, '\0') + about);
  std::int64_t base = 0;
  const auto records = remote->ListRecords().value();
  for (const auto& record : records) {
    if (record.id == id) base = record.revision;
  }
  REQUIRE(remote->PutRecord(
      id, base, sealed.empty() ? sync::Seal(key, id, "garbage") : sealed));
}

sync::Self SelfOf(const Folder& folder) {
  return sync::FindSelf(sync::State(folder.Path()),
                        folder.Config().key.vault_id)
      .value();
}

// A removal as version 0.1.0 made it.
std::string EarlierChange(const sync::VaultKey& key, const sync::Self& self,
                          const std::string& removed,
                          const std::string& content) {
  const nlohmann::json body = {
      {"vault", key.vault_id},
      {"number", sync::KeyNumber(key) + 1},
      {"before", sync::Hex(sync::ChangeHash(sync::LastChange(key)))},
      {"removed", removed},
      {"by", self.id},
      {"stay", {{self.id, sync::Hex(self.public_key)}}},
      {"keys",
       {{"lock", sync::Hex(sync::EarlierSealTo(EarlierLock(), content))}}}};
  const auto text = body.dump();
  const auto signature = sync::Sign(self, "mandua change 1\n" + text);
  return sync::Hex(sync::Hash(signature + text, sync::ProofKey(key))) + '\n' +
         sync::Hex(sync::Hash(signature + text, sync::CurrentProofKey(key))) +
         '\n' + sync::Hex(signature) + '\n' + text;
}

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
    const auto taken = sync::TakeChange(stolen.key, change, SelfOf(all.phone));
    CHECK(taken.later.back().empty());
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
  CHECK_FALSE(sync::MustConnect(all.phone.Path()));
  CHECK_THROWS(all.phone.Sync());
  // From then on it says so, wherever it is connected from.
  CHECK(sync::MustConnect(all.phone.Path()));
  {
    const sync::Setup setup(all.phone.Path());
    CHECK(setup.State().step == sync::SetupStep::kServer);
    const auto text = sync::TextOf(setup.State());
    CHECK(text.title == "Connect this device again");
    CHECK(text.explanation.find("Your notes are safe here") !=
          std::string::npos);
  }

  all.phone.Join(sync::InviteDevice(all.tablet.Path()));
  CHECK_FALSE(sync::MustConnect(all.phone.Path()));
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
  const auto self = SelfOf(all.tablet);
  const auto stranger = sync::FromSeed(std::string(32, 's'));
  const std::vector<std::string> staying = {all.laptop.Config().key.membership,
                                            before.membership};
  // Neither the server nor another device takes it.
  const auto refused = [&](const std::string& change) {
    CHECK_THROWS(sync::TakeChange(before, change, self));
    CHECK_FALSE(sync::ReadChange(before.vault_id, before.joining, change));
    CHECK_FALSE(sync::TellsRemoval(before, change, phone));
  };

  SECTION("altered") {
    for (std::size_t at = 0; at < good.size(); at += 97) {
      auto change = good;
      change[at] = change[at] == '0' ? '1' : '0';
      if (change != good) refused(change);
    }
  }
  SECTION("repeated, or out of order") {
    const auto after = all.laptop.Config().key;
    CHECK_THROWS(sync::TakeChange(after, good, self));
    CHECK_FALSE(all.server.store.PutChange(good, true));
  }
  SECTION("by somebody whom nobody let in") {
    refused(sync::MakeChange(before, stranger, staying, phone));
  }
  SECTION("with a member that the signer made up") {
    auto forged = before;
    const auto joining = sync::FromSeed(std::string(32, 'j'));
    forged.joining = joining.public_key;
    const auto membership =
        sync::MakeMembership(joining, before.vault_id, stranger, "credential");
    refused(sync::MakeChange(forged, stranger, {membership}, phone));
  }
  SECTION("by a device that was removed") {
    const auto now = all.laptop.Config().key;
    auto stolen = all.phone.Config().key;
    stolen.changes = now.changes;
    stolen.later = {std::string(32, 'g')};
    const auto change = sync::MakeChange(stolen, SelfOf(all.phone),
                                         {stolen.membership, before.membership},
                                         all.laptop.Id());
    CHECK_THROWS(sync::TakeChange(now, change, self));
    CHECK_FALSE(all.server.store.PutChange(change, false));
  }
  CHECK(sync::TellsRemoval(before, good, phone));
  CHECK_FALSE(sync::TellsRemoval(before, good, self.id));
  // One from before it connected says nothing about it.
  CHECK_FALSE(sync::TellsRemoval(all.laptop.Config().key, good, "another"));
}

TEST_CASE("nobody is let in without the passphrase") {
  Three all;
  const auto stolen = all.phone.Config();
  const auto ghost = sync::FromSeed(std::string(32, 'g'));
  const std::string credential(64, 'c');

  SECTION("by a device that says so") {
    // Whoever has it knows all but the passphrase.
    const auto membership = sync::MakeMembership(
        SelfOf(all.phone), stolen.key.vault_id, ghost, credential);
    CHECK_THROWS(all.phone.Connect()->Join(membership, credential));
  }
  SECTION("with the membership of another one") {
    CHECK_THROWS(all.phone.Connect()->Join(all.tablet.Config().key.membership,
                                           credential));
  }
  SECTION("with a code, which stays good for its owner") {
    const auto code = sync::InviteDevice(all.phone.Path());
    const auto remote = sync::Connect(sync::ParseConnectionCode(code));
    const auto membership =
        sync::MakeMembership(ghost, stolen.key.vault_id, ghost, credential);
    CHECK_THROWS(remote->Join(membership, credential));
    CHECK_THROWS(remote->List());
    CHECK_THROWS(remote->PutChange("x", false));
    CHECK_FALSE(remote->CreateVault(remote->Vault().value()));
    Folder wrong;
    CHECK_THROWS(wrong.Join(code, "wrong horse"));
    Folder owner;
    owner.Join(code);
    owner.Sync();
    CHECK(all.laptop.List().size() == 4);
  }
  SECTION("by the card of a device that is not there") {
    PutRecord(all.phone, "device", ghost.id, {});
    CHECK(all.laptop.List().size() == 3);
  }
}

TEST_CASE("a device that says nothing about itself is listed all the same") {
  Three all;
  sql::Execute(OpenBeside(all.server.directory.Path() / "server.sqlite").get(),
               "DELETE FROM records");
  const auto list = all.laptop.List();
  REQUIRE(list.size() == 3);
  CHECK(list[1].name == "Unnamed device");
  CHECK(sync::DeviceLabel(list[1], std::chrono::system_clock::now()) ==
        "Not seen yet");
  all.laptop.Remove(list[1].id);
  CHECK(all.laptop.List().size() == 2);
}

TEST_CASE("a damaged record does not keep a device from being removed") {
  Three all;
  const auto phone = all.phone.Id();
  PutRecord(all.phone, "device", phone, {});
  PutRecord(all.phone, "device", all.tablet.Id(), std::string(200, 'x'));
  all.laptop.Remove(phone);
  CHECK_THROWS_AS(all.phone.Sync(), sync::Removed);
  all.tablet.Sync();
}

TEST_CASE("a removed device cannot stay by changing what the server knows") {
  Three all;
  const auto stolen = all.phone.Config();
  const auto id = all.phone.Id();
  all.laptop.Remove(id);
  const auto remote = sync::Connect(stolen.server);
  CHECK_THROWS_AS(remote->List(), sync::Removed);
  CHECK_THROWS_AS(remote->Join(stolen.key.membership, stolen.server.token),
                  sync::Removed);
  // Nor with a code that it got from somebody.
  const auto code = sync::InviteDevice(all.laptop.Path());
  CHECK_FALSE(sync::Connect(sync::ParseConnectionCode(code))
                  ->Join(stolen.key.membership, stolen.server.token));
}

TEST_CASE("a change with a bad key locks nobody out for ever") {
  Three all;
  all.laptop.Write("a.md", "before");
  all.laptop.Sync();
  all.tablet.Sync();
  // The stolen one removes the tablet, and seals nonsense for the rest.
  const auto stolen = all.phone.Config().key;
  auto twisted = stolen;
  twisted.lock = sync::ReceiverFrom(std::string(32, 'l')).public_key;
  const auto body_of = [](const std::string& change) {
    return nlohmann::json::parse(change.substr(change.find('\n') + 1));
  };
  auto body = body_of(
      sync::MakeChange(stolen, SelfOf(all.phone),
                       {stolen.membership, all.laptop.Config().key.membership},
                       all.tablet.Id()));
  for (auto& [whom, sealed] : body["keys"].items()) {
    sealed = sync::Hex(std::string(1192, 'x'));
  }
  const auto text = body.dump();
  REQUIRE(all.phone.Connect()->PutChange(
      sync::Hex(sync::Sign(SelfOf(all.phone), "mandua change 3\n" + text)) +
          '\n' + text,
      true));
  CHECK_THROWS_MATCHES(all.laptop.Sync(), std::runtime_error,
                       MessageMatches(ContainsSubstring("Connect it again")));

  // The passphrase takes out whoever did it.
  all.laptop.Join(all.server.Code());
  all.laptop.Sync();
  CHECK_THROWS_AS(all.phone.Sync(), sync::Removed);
  CHECK(all.laptop.List().size() == 1);
  all.laptop.Write("a.md", "after");
  all.laptop.Sync();
  all.tablet.Join(all.server.Code());
  all.tablet.Sync();
  CHECK(all.tablet.Read("a.md") == "after");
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
    next.Join(sync::InviteDevice(laptop.Path()), secret);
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
    const auto database = OpenBeside(server.directory.Path() / "server.sqlite");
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
    CHECK_THROWS(remote->PutChange("x", true));
  }
  SECTION("and may be repeated if the answer was missed") {
    const auto invitation = sync::NewInvitation();
    server.store.Invite(invitation);
    const auto config = laptop.Config();
    const auto& membership = config.key.membership;
    const auto& credential = config.server.token;
    CHECK(server.store.Redeem(invitation, membership, credential) == true);
    CHECK(server.store.Redeem(invitation, membership, credential) == true);
    const auto other = first.Config();
    CHECK_FALSE(server.store.Redeem(invitation, other.key.membership,
                                    other.server.token));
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
    const auto open = OpenBeside(database);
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

TEST_CASE("restoring a backup lets nobody back in, nor leaves anybody out") {
  Three all;
  const auto stolen = all.phone.Config().server.token;
  const auto& directory = all.server.directory.Path();
  // Elsewhere, as the server runs here.
  const TemporaryDirectory other;
  const auto old = other.Path() / "old.sqlite";
  fs::copy_file(sync::BackUp(directory), old);
  all.laptop.Remove(all.phone.Id());
  Folder late;
  late.Join(sync::InviteDevice(all.laptop.Path()));

  fs::copy_file(sync::BackUp(directory), sync::ServerDatabase(other.Path()));
  sync::Restore(other.Path(), old);
  sync::ServerStore restored(sync::ServerDatabase(other.Path()));
  using Guest = sync::ServerStore::Guest;
  CHECK(restored.Changes().size() == 1);
  CHECK(restored.Recognize(stolen).guest == Guest::kRemoved);
  CHECK(restored.Recognize(late.Config().server.token).guest == Guest::kDevice);
}

TEST_CASE("a vault without a lock is refused, as removed devices can open it") {
  TestServer server;
  Folder laptop;
  server.store.CreateVault({"0123",
                            std::string(16, 's'),
                            kCheap.operations,
                            kCheap.memory,
                            "wrap",
                            "wrap",
                            {}});
  CHECK_THROWS_MATCHES(laptop.Join(server.Code()), std::runtime_error,
                       MessageMatches(ContainsSubstring("not read any more")));
}

TEST_CASE("a code made by a device tells if the server hides a removal") {
  Three all;
  all.laptop.Remove(all.phone.Id());
  const auto code = sync::InviteDevice(all.laptop.Path());
  const auto database =
      OpenBeside(all.server.directory.Path() / "server.sqlite");
  sql::Execute(database.get(), "DELETE FROM changes");
  Folder next;
  CHECK_THROWS_MATCHES(
      next.Join(code), std::runtime_error,
      MessageMatches(ContainsSubstring("device that was removed")));
}

TEST_CASE("what version 0.1.0 left goes on once the passphrase is given") {
  Three all(true);
  all.laptop.Write("a.md", "a");
  all.laptop.Sync();
  const auto phone = all.phone.Id();
  const auto database = all.server.directory.Path() / "server.sqlite";
  // A removal of then, with what came after it.
  auto key = all.laptop.Config().key;
  const std::string content(32, 'c');
  const bool damaged = GENERATE(false, true);
  const auto change =
      damaged ? EarlierChange(key, sync::FromSeed(std::string(32, 'x')), phone,
                              content)
                    .replace(0, 2, "00")
              : EarlierChange(key, SelfOf(all.laptop), phone, content);
  {
    const auto open = OpenBeside(database);
    const auto write =
        sql::Prepare(open.get(), "INSERT INTO changes VALUES(2, ?)");
    sql::Bind(open.get(), write.get(), 1, change);
    sql::Run(open.get(), write.get());
    sql::Execute(open.get(),
                 "UPDATE devices SET membership = '';"
                 "UPDATE vault SET joining = ''");
  }
  for (const auto* folder : {&all.laptop, &all.tablet, &all.phone}) {
    auto config = folder->Config();
    config.key.lock = EarlierLock();
    config.key.joining.clear();
    config.key.membership.clear();
    sync::SaveConfig(folder->Path(), config);
  }
  CHECK_THROWS_AS(all.laptop.Sync(), sync::Outdated);
  CHECK_THROWS_AS(all.phone.Connect()->List(), sync::Outdated);

  // Without the passphrase nobody says which key lets others in.
  const auto thief = sync::FromSeed(std::string(32, 't'));
  CHECK_FALSE(all.phone.Connect()->SetJoining(
      thief.public_key, sync::Hash(thief.public_key, "guess")));

  // With what the folder has, and no new code.
  for (const auto* folder : {&all.laptop, &all.tablet}) {
    sync::Joiner joiner(folder->Path(), folder->Config().server);
    REQUIRE_FALSE(joiner.Enter());
    CHECK_THROWS(joiner.Unlock("wrong horse"));
    joiner.Unlock(kPassphrase);
    joiner.Save();
    folder->Sync();
  }
  CHECK(all.laptop.List().size() == 2);
  CHECK(all.tablet.Read("a.md") == "a");
  all.tablet.Write("b.md", "b");
  all.tablet.Sync();
  all.laptop.Sync();
  CHECK(all.laptop.Read("b.md") == "b");
  all.laptop.Remove(all.tablet.Id());
  CHECK_THROWS_AS(all.tablet.Sync(), sync::Removed);
  Folder next;
  next.Join(sync::InviteDevice(all.laptop.Path()));
  next.Sync();
  CHECK(next.Read("a.md") == "a");
}

TEST_CASE("what version 0.1.1 left goes on once the passphrase is given") {
  Three all(true);
  all.laptop.Write("a.md", "a");
  all.laptop.Sync();
  all.tablet.Sync();
  const auto joining = sync::JoiningKey(kEarlierSecret);
  const auto path = all.server.directory.Path() / "server.sqlite";
  const auto database = OpenBeside(path);
  // Memberships of then did not say what opens a key that is sealed to them.
  const auto membership = [&](const Folder& folder) {
    const auto config = folder.Config();
    const auto body =
        nlohmann::json{
            {"vault", config.key.vault_id},
            {"key", sync::Hex(SelfOf(folder).public_key)},
            {"credential", sync::Hex(sync::Hash(config.server.token, {}))}}
            .dump();
    return sync::Hex(sync::Sign(joining, "mandua membership 1\n" + body)) +
           '\n' + body;
  };
  for (const auto* folder : {&all.laptop, &all.tablet, &all.phone}) {
    auto config = folder->Config();
    config.key.lock = EarlierLock();
    config.key.membership = membership(*folder);
    const auto write = sql::Prepare(
        database.get(), "UPDATE devices SET membership = ? WHERE id = ?");
    sql::Bind(database.get(), write.get(), 1, config.key.membership);
    sql::Bind(database.get(), write.get(), 2, SelfOf(*folder).id);
    sql::Run(database.get(), write.get());
    sync::SaveConfig(folder->Path(), config);
  }
  // A removal of then.
  const auto key = all.laptop.Config().key;
  const auto self = SelfOf(all.laptop);
  const auto phone = SelfOf(all.phone).id;
  const std::string content(32, 'c');
  const auto removal = [&](const sync::VaultKey& after) {
    const auto text =
        nlohmann::json{
            {"vault", key.vault_id},
            {"number", sync::KeyNumber(after) + 1},
            {"before", sync::Hex(sync::ChangeHash(sync::LastChange(after)))},
            {"removed", phone},
            {"by", self.id},
            {"stay", {membership(all.laptop), membership(all.tablet)}},
            {"commitment", sync::Hex(sync::Hash("mandua commitment", content))},
            {"past", sync::Hex(sync::Enclose(content, "mandua past 2", ""))},
            {"keys",
             {{"lock",
               sync::Hex(sync::EarlierSealTo(EarlierLock(), content))}}}}
            .dump();
    return sync::Hex(sync::Sign(self, "mandua change 2\n" + text)) + '\n' +
           text;
  };
  const auto change = removal(key);
  // None is stored any more, as any device could make one.
  CHECK_FALSE(all.server.store.PutChange(change, false));
  {
    const auto write =
        sql::Prepare(database.get(), "INSERT INTO changes VALUES(2, ?)");
    sql::Bind(database.get(), write.get(), 1, change);
    sql::Run(database.get(), write.get());
    const auto out = sql::Prepare(
        database.get(),
        "UPDATE devices SET change = ?, membership = 'removed' WHERE id = ?");
    sql::Bind(database.get(), out.get(), 1, change);
    sql::Bind(database.get(), out.get(), 2, phone);
    sql::Run(database.get(), out.get());
  }
  // As when the always-on device is updated, and starts.
  const sync::ServerStore started(path);
  CHECK_THROWS_AS(all.laptop.Sync(), sync::Outdated);
  CHECK_THROWS_AS(all.tablet.Connect()->List(), sync::Outdated);
  CHECK_THROWS_AS(all.phone.Connect()->List(), sync::Removed);
  CHECK(sync::MustConnect(all.laptop.Path()));
  // The membership of then lets nobody in.
  CHECK_THROWS(all.tablet.Connect()->Join(membership(all.tablet),
                                          all.tablet.Config().server.token));

  // With no new code, and the same passphrase or recovery key.
  for (const auto* folder : {&all.laptop, &all.tablet}) {
    sync::Joiner joiner(folder->Path(),
                        sync::NeedsPassphrase(folder->Path()).value());
    REQUIRE_FALSE(joiner.Enter());
    CHECK_THROWS(joiner.Unlock("wrong horse"));
    joiner.Unlock(folder == &all.laptop ? kPassphrase
                                        : sync::Hex(kEarlierRecovery));
    joiner.Save();
    folder->Sync();
    CHECK_FALSE(sync::MustConnect(folder->Path()));
  }
  // What is new has a key that was never sealed with X25519 alone; the one of
  // then still opens what it sealed.
  const auto now = all.tablet.Config().key;
  CHECK(now.changes == all.server.store.Changes());
  REQUIRE(now.later.size() == 2);
  CHECK(now.later[0] == content);
  CHECK_FALSE(now.later[1].empty());
  CHECK(now.later == all.laptop.Config().key.later);
  CHECK_FALSE(sync::EndsEarlier(now));
  // And nobody goes back to that.
  CHECK_THROWS(sync::TakeChange(now, removal(now), kEarlierSecret));
  CHECK_THROWS(sync::TakeChange(now, removal(now), SelfOf(all.tablet)));

  all.tablet.Write("b.md", "b");
  all.tablet.Sync();
  all.laptop.Sync();
  CHECK(all.laptop.Read("b.md") == "b");
  CHECK_THROWS_AS(all.phone.Sync(), sync::Removed);
  all.laptop.Remove(all.tablet.Id());
  CHECK_THROWS_AS(all.tablet.Sync(), sync::Removed);
  Folder next;
  next.Join(sync::InviteDevice(all.laptop.Path()));
  next.Sync();
  CHECK(next.Read("a.md") == "a");
  CHECK(next.Read("b.md") == "b");
}

TEST_CASE("only its receiver opens a sealed key, and only as it was sent") {
  const auto receiver = sync::ReceiverFrom(std::string(32, 'a'));
  CHECK(receiver.public_key ==
        sync::ReceiverFrom(std::string(32, 'a')).public_key);
  const std::string secret(32, 'k');
  const auto sealed = sync::SealTo(receiver.public_key, secret);
  CHECK(sync::OpenWith(receiver, sealed) == secret);
  CHECK(sync::SealTo(receiver.public_key, secret) != sealed);
  CHECK_FALSE(sync::OpenWith(sync::ReceiverFrom(std::string(32, 'b')), sealed));
  for (std::size_t i = 0; i < sealed.size(); ++i) {
    auto altered = sealed;
    altered[i] = static_cast<char>(altered[i] ^ 1);
    INFO(i);
    REQUIRE_FALSE(sync::OpenWith(receiver, altered));
  }
  CHECK_FALSE(sync::OpenWith(receiver, sealed.substr(1)));
  CHECK_FALSE(sync::OpenWith(receiver, ""));
  CHECK_THROWS(sync::SealTo(EarlierLock(), secret));
  // The lock needs what a vault never tells, besides what it opens.
  CHECK(sync::LockFrom(kEarlierSecret, std::string(32, 'v')).public_key !=
        sync::LockFrom(kEarlierSecret, std::string(32, 'w')).public_key);
}

TEST_CASE("a note deleted elsewhere tells who did it, and can come back") {
  Three all;
  all.laptop.Write("Plan.md", "the plan");
  all.laptop.Write("Old name.md", "the same text");
  all.laptop.Write("Stays.md", "another");
  all.laptop.Sync();
  all.phone.Sync();
  all.tablet.Sync();
  fs::remove(all.phone.Path() / "Plan.md");
  fs::rename(all.phone.Path() / "Old name.md",
             all.phone.Path() / "New name.md");
  all.phone.Sync();

  const auto report = all.laptop.Sync();
  CHECK(report.trashed.size() == 2);
  // The other one only changed its name.
  REQUIRE(report.removals.size() == 1);
  const auto& removal = report.removals[0];
  CHECK(removal.path == "Plan.md");
  const auto devices = all.laptop.List();
  const auto phone =
      std::find_if(devices.begin(), devices.end(), [&](const auto& device) {
        return device.id == all.phone.Id();
      });
  REQUIRE(phone != devices.end());
  CHECK(removal.by == phone->name);

  CHECK_FALSE(sync::TakenAway(report.removals, {"Another", "Old name"}));
  const auto taken = sync::TakenAway(report.removals, {"Another", "Plan"});
  REQUIRE(taken);
  CHECK(taken->text ==
        "Plan was deleted on " + phone->name + ". It is in the trash");
  REQUIRE(taken->deletions.size() == 1);
  REQUIRE(mandua::RestoreFromTrash(all.laptop.Path(), taken->deletions[0]));
  all.laptop.Sync();
  all.phone.Sync();
  all.tablet.Sync();
  for (const auto* each : {&all.laptop, &all.phone, &all.tablet}) {
    CHECK(each->Read("Plan.md") == "the plan");
  }
}

TEST_CASE("a code that was used opens nothing of the vault") {
  Three all;
  const auto access =
      sync::ParseConnectionCode(sync::InviteDevice(all.laptop.Path()));
  Folder other;
  sync::Joiner joiner(other.Path(), access);
  REQUIRE(joiner.HasVault());
  joiner.Unlock(kPassphrase);
  const auto late = sync::Connect(access);
  CHECK_THROWS_AS(late->Vault(), sync::Refused);
  CHECK_THROWS_AS(late->Changes(), sync::Refused);
  // Whoever used it can go on, as when keeping it failed.
  joiner.Unlock(kPassphrase);
  joiner.Save();
  other.Sync();
}
