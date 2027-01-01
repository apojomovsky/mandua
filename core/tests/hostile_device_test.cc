// What a device that was stolen, or a disk that fails, cannot do to the others.

#ifndef _WIN32
#include <arpa/inet.h>
#include <openssl/ssl.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <nlohmann/json.hpp>

#include "mandua/files.h"
#include "mandua/sync/devices.h"
#include "mandua/sync/http.h"
#include "mandua/sync/joiner.h"
#include "mandua/sync/sync.h"

#include "known_server.h"
#include "passing_remote.h"
#include "sqlite.h"
#include "sync/changes.h"
#include "sync/crypto.h"
#include "sync/self.h"
#include "sync/state.h"
#include "test_directory.h"

namespace {

namespace fs = std::filesystem;
namespace sql = mandua::sql;
namespace sync = mandua::sync;
using Guest = sync::ServerStore::Guest;

constexpr sync::KdfCost kCheap{1, 8U << 10U};
constexpr const char* kPassphrase = "correct horse";

struct Folder {
  TemporaryDirectory directory;

  [[nodiscard]] fs::path Path() const { return directory.Path(); }

  void Join(const std::string& code) const {
    sync::Joiner joiner(Path(), sync::ParseConnectionCode(code));
    if (joiner.HasVault()) {
      joiner.Unlock(kPassphrase);
    } else {
      joiner.Create(kPassphrase, kCheap);
    }
    joiner.Save();
  }

  [[nodiscard]] sync::DeviceConfig Config() const {
    return sync::LoadConfig(Path()).value();
  }

  [[nodiscard]] std::unique_ptr<sync::Remote> Connect() const {
    return sync::Connect(Config().server);
  }

  sync::Report Sync() const { return Sync(*Connect()); }

  sync::Report Sync(sync::Remote& remote) const {
    return sync::Synchronize(Path(), remote, Config().key);
  }

  [[nodiscard]] sync::Self Self() const {
    return sync::FindSelf(sync::State(Path()), Config().key.vault_id).value();
  }

  void Remove(const std::string& id) const {
    sync::RemoveDevice(Path(), *Connect(), Config().key, id);
  }

  void Write(const std::string& name, const std::string& text) const {
    mandua::WriteFileAtomically(Path() / name, text);
  }

  [[nodiscard]] std::string Read(const std::string& name) const {
    std::ifstream input(Path() / name, std::ios::binary);
    return {std::istreambuf_iterator<char>(input), {}};
  }
};

struct Three {
  TestServer server;
  Folder laptop, phone, tablet;

  Three() {
    laptop.Join(server.Code());
    laptop.Sync();
    for (const auto* next : {&phone, &tablet}) {
      next->Join(sync::InviteDevice(laptop.Path()));
      next->Sync();
    }
  }

  [[nodiscard]] fs::path Database() const {
    return server.directory.Path() / "server.sqlite";
  }
};

void Add(std::string& payload, std::string_view part) {
  constexpr unsigned byte = 0xff;
  for (int shift = 24; shift >= 0; shift -= 8) {
    payload +=
        static_cast<char>((part.size() >> static_cast<unsigned>(shift)) & byte);
  }
  payload += part;
}

// Stores what no device would, as one that knows the key can.
void Plant(const Folder& from, const std::string& path,
           const std::string& versions, const std::string& text) {
  const auto key = from.Config().key;
  const auto remote = from.Connect();
  const auto id = sync::ObjectId(key, path);
  std::string payload{'\2', '\0'};
  Add(payload, path);
  Add(payload, versions);
  payload += text;
  const auto now = remote->Get(id);
  REQUIRE(
      remote->Put(id, now ? now->revision : 0, sync::Seal(key, id, payload)));
}

// Counts what is brought.
class Counting : public PassingRemote {
 public:
  using PassingRemote::PassingRemote;
  std::optional<sync::Blob> Get(std::string_view id) override {
    ++count_;
    return remote_.Get(id);
  }
  [[nodiscard]] int Count() const { return count_; }

 private:
  int count_ = 0;
};

}  // namespace

TEST_CASE("a name that does not fit here does not stop the others") {
  Three all;
  Plant(all.phone, std::string(300, 'n') + ".md", "x:1\n", "text");
  all.laptop.Write("mine.md", "written later");
  CHECK(all.laptop.Sync().pending.size() == 1);
  CHECK(all.tablet.Sync().pending.size() == 1);
  CHECK(all.tablet.Read("mine.md") == "written later");
}

#ifdef _WIN32
TEST_CASE("names that Windows takes for one do not mix two notes") {
  Three all;
  all.laptop.Write("note.md", "mine");
  all.laptop.Sync();
  Plant(all.phone, "NOTE.md", "x:1\n", "another");
  for (int i = 0; i < 2; ++i) {
    CHECK(all.laptop.Sync().pending.size() == 1);
    CHECK(all.laptop.Read("note.md") == "mine");
  }
}

TEST_CASE("a path too long for Windows is not taken for a deletion") {
  Three all;
  const auto path = std::string(120, 'a') + '/' + std::string(120, 'b') + ".md";
  Plant(all.phone, path, "x:1\n", "text");
  const auto id = sync::ObjectId(all.laptop.Config().key, path);
  const auto revision = all.server.store.Get(id).value().revision;
  CHECK(all.laptop.Sync().pending.size() == 1);
  CHECK(all.laptop.Sync().pending.size() == 1);
  CHECK(all.server.store.Get(id).value().revision == revision);
}
#endif

TEST_CASE("both versions of a note with a very long name are kept") {
  Three all;
  // Letters of two bytes, so that the name could be cut inside one.
  std::string name;
  for (int i = 0; i < 124; ++i) name += "\u00f1";
  name += ".md";
  all.laptop.Write(name, "one\n");
  all.laptop.Sync();
  all.tablet.Sync();
  all.laptop.Write(name, "from the laptop\n");
  all.laptop.Sync();
  all.tablet.Write(name, "from the tablet\n");
  all.tablet.Write("zz.md", "after it");
  CHECK(all.tablet.Sync().conflicts.size() == 1);
  all.laptop.Sync();
  CHECK(all.laptop.Read("zz.md") == "after it");
  std::string everything;
  for (const auto& entry : fs::directory_iterator(all.laptop.Path())) {
    if (entry.is_regular_file()) {
      everything += all.laptop.Read(entry.path().filename().string());
    }
  }
  CHECK(everything.find("from the laptop") != std::string::npos);
  CHECK(everything.find("from the tablet") != std::string::npos);
}

TEST_CASE("the highest count does not undo what is written later") {
  Three all;
  all.laptop.Write("note.md", "start\n");
  all.laptop.Sync();
  all.tablet.Sync();
  const auto top = std::to_string(std::numeric_limits<std::int64_t>::max());
  Plant(all.phone, "note.md",
        all.laptop.Self().id + ":" + top + "\n" + all.tablet.Self().id + ":" +
            top + "\n",
        "start\n");
  all.laptop.Sync();
  all.tablet.Sync();
  all.laptop.Remove(all.phone.Self().id);
  for (const auto* text : {"an hour of work\n", "and one more\n"}) {
    all.laptop.Write("note.md", text);
    all.laptop.Sync();
    all.tablet.Sync();
    all.laptop.Sync();
    CHECK(all.laptop.Read("note.md") == text);
    CHECK(all.tablet.Read("note.md") == text);
  }
}

TEST_CASE("what is left out is brought only once") {
  Three all;
  const auto remote = all.phone.Connect();
  constexpr int most = 3;
  for (int i = 0; i < most; ++i) {
    REQUIRE(remote->Put(std::string(63, 'a') + std::to_string(i), 0, "junk"));
  }
  Plant(all.phone, std::string(300, 'n') + ".md", "x:1\n", "text");
  all.laptop.Sync();
  all.tablet.Sync();
  for (const auto* folder : {&all.laptop, &all.tablet, &all.laptop}) {
    // Those of the junk that the other asked for again are looked at once more.
    folder->Sync();
    const auto real = folder->Connect();
    Counting counting(*real);
    CHECK(folder->Sync(counting).pending.size() == most + 1);
    CHECK(counting.Count() == 0);
  }
}

TEST_CASE("a file damaged in the server comes back from who has it") {
  Three all;
  all.laptop.Write("note.md", "good\n");
  all.laptop.Sync();
  all.tablet.Sync();
  const auto id = sync::ObjectId(all.laptop.Config().key, "note.md");
  sql::Execute(OpenBeside(all.Database()).get(),
               ("UPDATE objects SET data = zeroblob(length(data)) "
                "WHERE id = '" +
                id + "'")
                   .c_str());
  Folder fresh;
  fresh.Join(sync::InviteDevice(all.laptop.Path()));
  CHECK(fresh.Sync().pending.size() == 1);
  all.laptop.Sync();
  CHECK(fresh.Sync().pending.empty());
  CHECK(fresh.Read("note.md") == "good\n");
}

TEST_CASE("the server takes no change of key without a signature") {
  Three all;
  const nlohmann::json body = {{"vault", "x"},
                               {"number", 2},
                               {"before", sync::Hex(sync::ChangeHash(""))},
                               {"removed", all.tablet.Self().id},
                               {"by", "nobody"},
                               {"stay", nlohmann::json::object()}};
  CHECK_FALSE(
      all.phone.Connect()->PutChange("00\n00\n00\n" + body.dump(), false));
  all.laptop.Sync();
  all.tablet.Sync();
}

TEST_CASE("the server takes no change of key larger than it has to be") {
  Three all;
  const auto key = all.phone.Config().key;
  const auto self = all.phone.Self();
  const std::vector<std::string> stay = {key.membership,
                                         all.laptop.Config().key.membership};
  const auto good = sync::MakeChange(key, self, stay, all.tablet.Self().id);
  auto body = nlohmann::json::parse(good.substr(good.find('\n') + 1));
  body["filler"] = std::string(1U << 20U, 'f');
  const auto text = body.dump();
  const auto large =
      sync::Hex(sync::Sign(self, "mandua change 3\n" + text)) + '\n' + text;
  const auto remote = all.phone.Connect();
  CHECK_FALSE(remote->PutChange(large, true));
  // Nor one that removes nobody, as there would be no end of them.
  CHECK_FALSE(remote->PutChange(sync::MakeChange(key, self, stay, ""), false));
  CHECK(remote->PutChange(good, true));
}

TEST_CASE("a device that was not updated comes in again after a removal") {
  Three all;
  const auto token = all.phone.Config().server.token;
  sql::Execute(OpenBeside(all.Database()).get(),
               ("UPDATE devices SET membership = '' WHERE id = '" +
                all.phone.Self().id + "'")
                   .c_str());
  CHECK(all.server.store.Recognize(token).guest == Guest::kOutdated);
  all.laptop.Remove(all.tablet.Self().id);
  CHECK(all.server.store.Recognize(token).guest == Guest::kNobody);
}

#ifndef _WIN32

namespace {

// A connection that sends a request at its own pace.
class Slow {
 public:
  explicit Slow(int port) : socket_(socket(AF_INET, SOCK_STREAM, 0)) {
    sockaddr_in to{};
    to.sin_family = AF_INET;
    to.sin_port = htons(static_cast<std::uint16_t>(port));
    to.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    REQUIRE(connect(socket_, reinterpret_cast<sockaddr*>(&to), sizeof(to)) ==
            0);
    static SSL_CTX* const context = SSL_CTX_new(TLS_client_method());
    ssl_ = SSL_new(context);
    SSL_set_fd(ssl_, socket_);
    REQUIRE(SSL_connect(ssl_) == 1);
  }
  Slow(const Slow&) = delete;
  Slow& operator=(const Slow&) = delete;
  ~Slow() {
    SSL_free(ssl_);
    close(socket_);
  }

  void Start(const std::string& request, const std::string& secret,
             std::size_t length) {
    Send(request + " HTTP/1.1\r\nHost: x\r\nAuthorization: Bearer " + secret +
         "\r\nContent-Length: " + std::to_string(length) + "\r\n\r\n");
  }

  void Send(const std::string& text) {
    SSL_write(ssl_, text.data(), static_cast<int>(text.size()));
  }

  [[nodiscard]] std::string Group() const {
    const char* group = SSL_get0_group_name(ssl_);
    return group == nullptr ? std::string() : group;
  }

  // Returns the status, or nothing if it was closed.
  std::string Status() {
    std::string answer(4096, '\0');
    const int count =
        SSL_read(ssl_, answer.data(), static_cast<int>(answer.size()));
    return count < 12 ? std::string() : answer.substr(9, 3);
  }

 private:
  int socket_;
  SSL* ssl_ = nullptr;
};

}  // namespace

TEST_CASE("a recorded connection does not wait for a quantum computer") {
  const TestServer server;
  CHECK(Slow(server.port).Group() == "X25519MLKEM768");
}

TEST_CASE("a device with many slow requests can still be removed") {
  Three all;
  const bool with_code = GENERATE(false, true);
  const auto secret = with_code
                          ? sync::ParseConnectionCode(all.server.Code()).token
                          : all.phone.Config().server.token;
  const std::string request =
      with_code ? "POST /v1/devices"
                : "PUT /v1/objects/" + std::string(64, 'a') + "?base=0";
  std::vector<std::unique_ptr<Slow>> held;
  for (int i = 0; i < 128; ++i) {
    held.push_back(std::make_unique<Slow>(all.server.port));
    held.back()->Start(request, secret, 1000000);
  }
  const auto start = std::chrono::steady_clock::now();
  all.laptop.Remove(all.phone.Self().id);
  all.laptop.Sync();
  CHECK(std::chrono::steady_clock::now() - start < std::chrono::seconds(5));
  if (with_code) return;
  // None of its own is left.
  for (const auto& each : held) CHECK(each->Status().empty());
}

TEST_CASE("what a device began to ask is not done once it is removed") {
  Three all;
  const auto secret = all.phone.Config().server.token;
  const auto id = std::string(64, 'a');
  const auto invitation = sync::NewInvitation();
  Slow put(all.server.port);
  Slow invite(all.server.port);
  put.Start("PUT /v1/objects/" + id + "?base=0", secret, 4);
  invite.Start("POST /v1/invitations", secret, invitation.size());
  put.Send("jun");
  invite.Send(invitation.substr(1));
  // Until the server has read them.
  std::this_thread::sleep_for(std::chrono::milliseconds(300));
  all.laptop.Remove(all.phone.Self().id);
  put.Send("k");
  invite.Send("x");
  CHECK(put.Status() != "200");
  CHECK(invite.Status() != "201");
  CHECK_FALSE(all.server.store.Get(id));
}

#endif
