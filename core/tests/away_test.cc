// Synchronizing from another network, over a relay of this computer.
#ifndef _WIN32

#include <sys/wait.h>
#include <unistd.h>

#include <array>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <thread>

#include <catch2/catch_test_macros.hpp>

#include "mandua/files.h"
#include "mandua/sync/devices.h"
#include "mandua/sync/http.h"
#include "mandua/sync/sync.h"

#include "sync/reach.h"
#include "sync/state.h"
#include "test_directory.h"
#include "test_server.h"

namespace {

namespace sync = mandua::sync;

constexpr const char* kPassphrase = "correct horse";
// Nobody listens there.
constexpr const char* kNobody = "https://127.0.0.1:1";

// Ends with the test, as its input does.
class Relay {
 public:
  Relay() {
    std::array<int, 2> in = {};
    std::array<int, 2> out = {};
    REQUIRE(pipe(in.data()) == 0);
    REQUIRE(pipe(out.data()) == 0);
    child_ = fork();
    if (child_ == 0) {
      dup2(in[0], STDIN_FILENO);
      dup2(out[1], STDOUT_FILENO);
      for (const int each : {in[0], in[1], out[0], out[1]}) close(each);
      execl("/opt/reach/bin/relay", "relay", nullptr);
      _exit(1);
    }
    close(in[0]);
    close(out[1]);
    input_ = in[1];
    for (char c = 0; read(out[0], &c, 1) == 1 && c != '\n';) address_ += c;
    close(out[0]);
    REQUIRE(address_.starts_with("http://127.0.0.1:"));
  }
  Relay(const Relay&) = delete;
  Relay& operator=(const Relay&) = delete;
  ~Relay() {
    close(input_);
    waitpid(child_, nullptr, 0);
  }

  [[nodiscard]] const std::string& Address() const { return address_; }

 private:
  pid_t child_ = 0;
  int input_ = -1;
  std::string address_;
};

struct Folder {
  TemporaryDirectory directory;

  void Write(const std::string& name, const std::string& text) const {
    mandua::WriteFileAtomically(directory.Path() / name, text);
  }
  [[nodiscard]] std::string Read(const std::string& name) const {
    std::ifstream input(directory.Path() / name, std::ios::binary);
    return {std::istreambuf_iterator<char>(input),
            std::istreambuf_iterator<char>()};
  }
  [[nodiscard]] sync::DeviceConfig Config() const {
    return sync::LoadConfig(directory.Path()).value();
  }
  void Sync() const {
    const auto config = Config();
    sync::Synchronize(directory.Path(), *sync::Connect(config.server),
                      config.key);
  }
  // Goes to a network where the address of home is of `who`.
  void Leave(const std::string& who) const {
    auto config = Config();
    config.server.url = who;
    sync::SaveConfig(directory.Path(), config);
  }
  // The always-on device may still be looking for its relay.
  void SyncSoon() const {
    for (int attempt = 0;; ++attempt) {
      try {
        return Sync();
      } catch (const sync::Unreachable&) {
        if (attempt == 20) throw;
        std::this_thread::sleep_for(std::chrono::milliseconds(250));
      }
    }
  }
};

struct Home {
  Relay relay;
  TestServer server;
  Folder laptop;
  Folder phone;

  Home() {
    server.Connect(laptop.directory.Path(), kPassphrase);
    server.Connect(phone.directory.Path(), kPassphrase);
  }
  void Choose(const std::vector<std::string>& relays) const {
    sync::Connect(laptop.Config().server)->ChooseRelays(relays);
    phone.Sync();
  }
};

}  // namespace

TEST_CASE("a device synchronizes from another network, if that was chosen") {
  const Home home;
  CHECK_FALSE(home.phone.Config().server.away.chosen);
  home.Choose({home.relay.Address()});
  const auto away = home.phone.Config().server.away;
  CHECK(away.chosen);
  CHECK(away.relays == std::vector{home.relay.Address()});
  CHECK(away.id.size() == 64);

  // Where nobody has that address, and where somebody else does.
  TestServer stranger;
  home.phone.Leave(kNobody);
  home.phone.Write("a.md", "from away");
  home.phone.SyncSoon();
  home.laptop.Sync();
  CHECK(home.laptop.Read("a.md") == "from away");
  home.phone.Leave(stranger.Access().url);
  home.laptop.Write("b.md", std::string(3U << 20U, 'b'));
  home.laptop.Sync();
  home.phone.Sync();
  CHECK(home.phone.Read("b.md").size() == 3U << 20U);

  // A removed one gets nothing this way either.
  const auto config = home.laptop.Config();
  const auto devices =
      sync::ListDevices(home.laptop.directory.Path(),
                        *sync::Connect(config.server), config.key)
          .value();
  REQUIRE(devices.size() == 2);
  sync::RemoveDevice(home.laptop.directory.Path(),
                     *sync::Connect(config.server), config.key,
                     devices[devices[0].ours ? 1 : 0].id);
  CHECK_THROWS_AS(home.phone.Sync(), sync::Removed);
}

TEST_CASE("only at home, another network is not tried") {
  const Home home;
  home.Choose({});
  CHECK(home.phone.Config().server.away.chosen);
  CHECK(home.phone.Config().server.away.relays.empty());
  home.phone.Leave(kNobody);
  CHECK_THROWS_AS(home.phone.Sync(), sync::Unreachable);
}

TEST_CASE("changing the relays from another network works too") {
  const Home home;
  const Relay other;
  home.Choose({home.relay.Address()});
  home.phone.Leave(kNobody);
  home.phone.SyncSoon();
  sync::Connect(home.phone.Config().server)->ChooseRelays({other.Address()});
  home.laptop.Sync();
  CHECK(home.laptop.Config().server.away.relays ==
        std::vector{other.Address()});
  home.laptop.Leave(kNobody);
  home.laptop.Write("c.md", "c");
  home.laptop.SyncSoon();
}

TEST_CASE("only addresses of relays are kept") {
  CHECK(sync::AreRelays({}));
  CHECK(sync::AreRelays({"https://relay.example.org"}));
  CHECK_FALSE(sync::AreRelays({"http://relay.example.org"}));
  CHECK_FALSE(sync::AreRelays({"https://"}));
  CHECK_FALSE(sync::AreRelays({"https://a\nhttps://b"}));
  CHECK_FALSE(sync::AreRelays({"https://" + std::string(300, 'a')}));
  CHECK_FALSE(sync::AreRelays(std::vector<std::string>(9, "https://a.org")));
  const Home home;
  CHECK_THROWS(sync::Connect(home.laptop.Config().server)
                   ->ChooseRelays({"ftp://relay.example.org"}));
  CHECK_FALSE(sync::Connect(home.laptop.Config().server)->WhereAway()->chosen);
}

#endif
