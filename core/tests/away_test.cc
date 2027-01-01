// Synchronizing from another network, over a relay of this computer.
#ifndef _WIN32

#include "mandua/sync/away.h"

#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "mandua/files.h"
#include "mandua/sync/devices.h"
#include "mandua/sync/http.h"
#include "mandua/sync/setup.h"
#include "mandua/sync/status.h"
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

// Ends with the test, as its input does. An emulated phone has no such program,
// and uses the two of the computer that MANDUA_RELAYS names, in turns.
class Relay {
 public:
  Relay() {
    if (const char* lent = std::getenv("MANDUA_RELAYS")) {
      static int turn = 0;
      const std::string both = lent;
      const auto comma = both.find(',');
      REQUIRE(comma != std::string::npos);
      address_ =
          turn++ % 2 == 0 ? both.substr(0, comma) : both.substr(comma + 1);
      return;
    }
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
    if (input_ < 0) return;
    close(input_);
    waitpid(child_, nullptr, 0);
  }

  [[nodiscard]] const std::string& Address() const { return address_; }

 private:
  pid_t child_ = 0;
  int input_ = -1;
  std::string address_;
};

// Stands before a relay, and keeps what goes through.
class Listener {
 public:
  explicit Listener(const std::string& relay)
      : relay_(static_cast<std::uint16_t>(
            std::stoi(relay.substr(relay.rfind(':') + 1)))) {
    door_ = socket(AF_INET, SOCK_STREAM, 0);
    REQUIRE(door_ >= 0);
    auto place = Place(0);
    REQUIRE(bind(door_, reinterpret_cast<sockaddr*>(&place), sizeof(place)) ==
            0);
    REQUIRE(listen(door_, 16) == 0);
    socklen_t size = sizeof(place);
    getsockname(door_, reinterpret_cast<sockaddr*>(&place), &size);
    address_ = "http://127.0.0.1:" + std::to_string(ntohs(place.sin_port));
    thread_ = std::thread([this] {
      Pass();
    });
  }
  Listener(const Listener&) = delete;
  Listener& operator=(const Listener&) = delete;
  ~Listener() {
    stopping_ = true;
    thread_.join();
    close(door_);
  }

  [[nodiscard]] const std::string& Address() const { return address_; }

  // What went through until now.
  [[nodiscard]] std::string Heard() {
    const std::lock_guard lock(mutex_);
    return heard_;
  }

 private:
  static sockaddr_in Place(std::uint16_t port) {
    sockaddr_in place = {};
    place.sin_family = AF_INET;
    place.sin_port = htons(port);
    place.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    return place;
  }

  void Pass() {
    std::vector<std::pair<int, int>> pairs;
    while (!stopping_) {
      std::vector<pollfd> wait = {{door_, POLLIN, 0}};
      for (const auto& [from, to] : pairs) wait.push_back({from, POLLIN, 0});
      if (poll(wait.data(), wait.size(), 50) <= 0) continue;
      for (std::size_t i = wait.size(); i-- > 1;) {
        if (wait[i].revents == 0) continue;
        const auto [from, to] = pairs[i - 1];
        std::array<char, 65536> piece = {};
        const auto read = recv(from, piece.data(), piece.size(), 0);
        if (read <= 0) {
          // The other half ends by itself when its side does.
          shutdown(to, SHUT_WR);
          pairs.erase(pairs.begin() + static_cast<std::ptrdiff_t>(i) - 1);
          continue;
        }
        for (ssize_t sent = 0; sent < read;) {
          const auto now =
              send(to, piece.data() + sent,
                   static_cast<std::size_t>(read - sent), MSG_NOSIGNAL);
          if (now <= 0) break;
          sent += now;
        }
        const std::lock_guard lock(mutex_);
        heard_.append(piece.data(), static_cast<std::size_t>(read));
      }
      if (wait[0].revents != 0) {
        const int in = accept(door_, nullptr, nullptr);
        const int out = socket(AF_INET, SOCK_STREAM, 0);
        const auto place = Place(relay_);
        if (in < 0 || out < 0 ||
            connect(out, reinterpret_cast<const sockaddr*>(&place),
                    sizeof(place)) != 0) {
          if (in >= 0) close(in);
          if (out >= 0) close(out);
          continue;
        }
        sockets_.insert(sockets_.end(), {in, out});
        pairs.insert(pairs.end(), {{in, out}, {out, in}});
      }
    }
    for (const int each : sockets_) close(each);
  }

  std::uint16_t relay_ = 0;
  int door_ = -1;
  std::string address_;
  std::atomic<bool> stopping_{false};
  std::mutex mutex_;
  std::string heard_;
  // Closed at the end, so that no number is used twice.
  std::vector<int> sockets_;
  std::thread thread_;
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
  TestServer server{/*asks=*/true};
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

TEST_CASE("another network: the relay sees no name, text or key") {
  const Home home;
  Listener listener(home.relay.Address());
  home.Choose({listener.Address()});
  home.phone.Leave(kNobody);
  home.phone.Write("Diary of Ana.md", "a secret that nobody reads");
  home.phone.SyncSoon();
  home.laptop.Sync();
  REQUIRE(home.laptop.Read("Diary of Ana.md") == "a secret that nobody reads");
  const auto heard = listener.Heard();
  // It was indeed by there.
  CHECK(heard.size() > 1000);
  CHECK(heard.find("Diary") == std::string::npos);
  CHECK(heard.find("nobody reads") == std::string::npos);
  CHECK(heard.find(home.phone.Config().server.token) == std::string::npos);
  CHECK(heard.find(home.phone.Config().key.key) == std::string::npos);
  CHECK(heard.find("/v1/") == std::string::npos);
}

TEST_CASE("a new device connects from another network") {
  Home home;
  home.Choose({home.relay.Address()});
  home.laptop.Write("a.md", "from home");
  home.laptop.Sync();
  for (const auto& code :
       {home.server.Code(), sync::InviteDevice(home.laptop.directory.Path())}) {
    auto access = sync::ParseConnectionCode(code);
    access.url = kNobody;
    const Folder tablet;
    for (int attempt = 0;; ++attempt) {
      try {
        sync::Joiner joiner(tablet.directory.Path(), access);
        REQUIRE(joiner.HasVault());
        joiner.Unlock(kPassphrase);
        joiner.Save();
        break;
      } catch (const sync::Unreachable&) {
        REQUIRE(attempt < 20);
        std::this_thread::sleep_for(std::chrono::milliseconds(250));
      }
    }
    tablet.Sync();
    CHECK(tablet.Read("a.md") == "from home");
  }
  home.Choose({});
  for (const auto& code :
       {home.server.Code(), sync::InviteDevice(home.laptop.directory.Path())}) {
    CHECK(sync::ParseConnectionCode(code).away == sync::Away{});
  }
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

TEST_CASE("relays: it is asked once, for all the devices") {
  using sync::SetupStep;
  TestServer server(/*asks=*/true);
  const auto wait = [](const sync::Setup& setup) {
    while (setup.State().busy) {
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return setup.State();
  };
  constexpr sync::KdfCost cheap{1, 8U << 10U};
  const Folder first;
  const Folder second;
  {
    sync::Setup setup(first.directory.Path(), {}, cheap);
    setup.Join(server.Code());
    wait(setup);
    setup.Create(kPassphrase, kPassphrase);
    CHECK(wait(setup).step == SetupStep::kRecovery);
    setup.ConfirmSaved();
    const auto asked = setup.State();
    CHECK(asked.step == SetupStep::kAway);
    CHECK(asked.configured);
    CHECK(asked.may_leave);
    CHECK(sync::TextOf(asked).explanation.find("run by n0") !=
          std::string::npos);
    // Nothing is used until somebody answers.
    CHECK_FALSE(first.Config().server.away.chosen);
  }
  {
    // Who closed it without answering is not taken by a yes nor by a no.
    sync::Setup setup(second.directory.Path());
    setup.Join(server.Code());
    wait(setup);
    setup.Unlock(kPassphrase);
    CHECK(wait(setup).step == SetupStep::kAway);
    setup.Choose(false);
    CHECK(wait(setup).step == SetupStep::kDone);
    CHECK(second.Config().server.away.chosen);
  }
  const Folder third;
  sync::Setup setup(third.directory.Path());
  setup.Join(server.Code());
  wait(setup);
  setup.Unlock(kPassphrase);
  CHECK(wait(setup).step == SetupStep::kDone);

  // And can be changed from any of them.
  const Relay relay;
  first.Sync();
  sync::AwayChoice choice(first.directory.Path());
  CHECK(choice.State().possible);
  CHECK(sync::AwayLabel(choice.State().away) == "Only at home");
  choice.Choose({relay.Address()});
  while (choice.State().busy) {
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
  CHECK(choice.State().error.empty());
  CHECK(sync::AwayLabel(choice.State().away) ==
        "Anywhere, with your own relay");
  third.Sync();
  CHECK(third.Config().server.away.relays == std::vector{relay.Address()});
}

TEST_CASE("relays: one's own choice is not an error away from home") {
  const Home home;
  home.Choose({});
  home.phone.Leave(kNobody);
  sync::AutoStatus status;
  status.state = sync::AutoState::kFailed;
  status.unreachable = true;
  const auto trouble = sync::Explain(home.phone.directory.Path(), status,
                                     std::chrono::system_clock::now());
  REQUIRE(trouble);
  CHECK(trouble->title == "Not at home");
}

TEST_CASE("one's own relay is tried before it is used") {
  const Home home;
  std::atomic<int> told = 0;
  sync::AwayChoice choice(home.phone.directory.Path(), [&told] {
    ++told;
  });
  const auto use = [&](const std::string& typed) {
    const int before = told;
    choice.UseOwn(typed);
    for (int i = 0; i < 1500 && told == before; ++i) {
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return choice.State();
  };
  choice.UseOwn("http://relay.example.org");
  CHECK_FALSE(choice.State().error.empty());
  CHECK_FALSE(choice.State().busy);
  // Nobody is there.
  CHECK_FALSE(use("http://127.0.0.1:1").error.empty());
  CHECK_FALSE(choice.State().away.chosen);
  const auto now = use(" " + home.relay.Address() + "\n");
  CHECK(now.error.empty());
  CHECK(now.away.relays == std::vector{home.relay.Address()});
  CHECK(sync::AwayLabel(now.away) == "Anywhere, with your own relay");
}

TEST_CASE("the address of a relay is read as people write it") {
  CHECK(sync::ReadRelay("relay.example.org") == "https://relay.example.org");
  CHECK(sync::ReadRelay(" Https://Relay.example.org/?token=Ab ") ==
        "https://Relay.example.org/?token=Ab");
  for (const char* wrong :
       {"", " ", "http://relay.example.org", "ftp://a", "a b", "a,b", "a~b"}) {
    CAPTURE(wrong);
    CHECK_THROWS_AS(sync::ReadRelay(wrong), std::invalid_argument);
  }
}

TEST_CASE("only addresses of relays are kept") {
  CHECK(sync::AreRelays({}));
  CHECK(sync::AreRelays({"https://relay.example.org"}));
  CHECK_FALSE(sync::AreRelays({"http://relay.example.org"}));
  // What comes before an @ is not where it connects to.
  CHECK(sync::AreRelays({"http://127.0.0.1:18801"}));
  CHECK(sync::AreRelays({"http://127.0.0.1:18801/?token=abc"}));
  CHECK_FALSE(sync::AreRelays({"http://127.0.0.1:1@relay.example.org"}));
  CHECK_FALSE(sync::AreRelays({"http://127.0.0.1:"}));
  CHECK_FALSE(sync::AreRelays({"https://home.example.org@192.0.2.5"}));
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
