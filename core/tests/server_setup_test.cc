#include "mandua/sync/server_setup.h"

#ifndef __ANDROID__
#ifdef __linux__

#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <chrono>
#include <csignal>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <memory>
#include <string>
#include <thread>

#include <catch2/catch_test_macros.hpp>

#include "mandua/about.h"
#include "mandua/places.h"
#include "mandua/sync/auto_sync.h"
#include "mandua/sync/data_directory.h"
#include "mandua/sync/home_server.h"
#include "mandua/sync/http.h"
#include "mandua/sync/joiner.h"
#include "mandua/sync/sync.h"

#include "sync/home_data.h"
#include "test_directory.h"

namespace {

using namespace std::chrono_literals;
namespace fs = std::filesystem;
namespace sync = mandua::sync;
using sync::ServerProblem;
using sync::ServerSetup;
using sync::ServerSetupState;
using sync::ServerStep;

constexpr const char* kPassphrase = "correct horse";
constexpr const char* kPassword = "river stone";
constexpr mandua::sync::KdfCost kCheap{1, 8U << 10U};

std::string Read(const fs::path& file) {
  std::ifstream input(file, std::ios::binary);
  return {std::istreambuf_iterator<char>(input), {}};
}

void WriteTo(const fs::path& file, const std::string& text) {
  fs::create_directories(file.parent_path());
  std::ofstream(file) << text;
}

void WriteProgram(const fs::path& file, const std::string& text) {
  WriteTo(file, text);
  fs::permissions(file, fs::perms::owner_all);
}

// A port that nobody uses, most likely.
int FreePort() {
  const int one = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
  REQUIRE(one >= 0);
  sockaddr_in place = {};
  place.sin_family = AF_INET;
  socklen_t size = sizeof(place);
  auto* const address = reinterpret_cast<sockaddr*>(&place);
  const bool found =
      bind(one, address, size) == 0 && getsockname(one, address, &size) == 0;
  close(one);
  REQUIRE(found);
  return ntohs(place.sin_port);
}

// The other computer: a home directory, and something that passes for ssh and
// runs there what it is given. It has no systemd, so cron is used.
class Far {
 public:
  Far() {
    const auto self = fs::read_symlink("/proc/self/exe").parent_path();
    WriteProgram(
        programs_ / "mandua-server",
        "#!/bin/sh\nexec '" + (self / "mandua-server").string() + "' \"$@\"\n");
    WriteTo(programs_ / "lib" / "libmandua.so", "library");
    WriteTo(programs_ / "lib" / "libmandua_reach.so", "library");
    WriteProgram(bin_ / "crontab",
                 "#!/bin/sh\nfile=$HOME/../crontab\n"
                 "if [ \"$1\" = -l ]; then exec cat \"$file\"; fi\n"
                 "cat >\"$file.new\" && mv \"$file.new\" \"$file\"\n");
    WriteProgram(bin_ / "systemctl", "#!/bin/sh\nexit 1\n");
    fs::create_directories(Home());
    WriteProgram(Ssh(),
                 "#!/bin/sh\nfar='" + directory_.Path().string() + "'\n" + R"sh(
{ echo "$@"; env; } >>"$far/log"
if [ -e "$far/silent" ]; then echo "ssh: connect to host: Connection refused" >&2; exit 255; fi
if [ -e "$far/changed" ]; then echo "@ REMOTE HOST IDENTIFICATION HAS CHANGED! @" >&2; exit 255; fi
if [ "$("$SSH_ASKPASS" "ana's password: ")" != "river stone" ]; then
  echo "ana@host: Permission denied (publickey,password)." >&2
  exit 255
fi
while [ "$1" != -- ]; do shift; done
while [ -e "$far/slow" ]; do sleep 0.05; done
address=$(cat "$far/address" 2>/dev/null || echo 127.0.0.1)
echo "A greeting of the shell of the user"
cd "$far/home" && exec env -i HOME="$far/home" PATH="$far/bin:$PATH" \
  SSH_CONNECTION="127.0.0.1 50000 $address 22" sh -c "$3"
)sh");
  }
  ~Far() {
    // What begins with the computer there.
    const auto pid = Read(Programs() / "pid");
    if (!pid.empty()) kill(std::stoi(pid), SIGTERM);
    for (int i = 0; i < 100 && !pid.empty(); ++i) {
      if (kill(std::stoi(pid), 0) != 0) break;
      std::this_thread::sleep_for(20ms);
    }
  }
  Far(const Far&) = delete;
  Far& operator=(const Far&) = delete;

  [[nodiscard]] fs::path Home() const { return directory_.Path() / "home"; }
  [[nodiscard]] fs::path Data() const { return Home() / "mandua-server"; }
  [[nodiscard]] fs::path Programs() const {
    return Home() / ".local/lib/mandua-server";
  }
  [[nodiscard]] fs::path Ssh() const { return directory_.Path() / "ssh"; }
  [[nodiscard]] std::string Log() const {
    return Read(directory_.Path() / "log");
  }
  [[nodiscard]] std::string Crontab() const {
    return Read(directory_.Path() / "crontab");
  }
  void Set(const std::string& name, const std::string& value = "") const {
    WriteTo(directory_.Path() / name, value);
  }
  void Unset(const std::string& name) const {
    fs::remove(directory_.Path() / name);
  }
  void Replace(const std::string& program, const std::string& text) const {
    WriteProgram(bin_ / program, "#!/bin/sh\n" + text + "\n");
  }
  [[nodiscard]] sync::ServerSetupOptions Options() const {
    return {Ssh().string(), programs_, port, true, 200ms};
  }

  const int port = FreePort();

 private:
  const TemporaryDirectory directory_;
  const fs::path programs_ = directory_.Path() / "programs";
  const fs::path bin_ = directory_.Path() / "bin";
};

ServerSetupState Wait(const ServerSetup& setup) {
  const auto until = std::chrono::steady_clock::now() + 60s;
  while (setup.State().busy) {
    REQUIRE(std::chrono::steady_clock::now() < until);
    std::this_thread::sleep_for(10ms);
  }
  return setup.State();
}

ServerSetupState Install(ServerSetup& setup,
                         const std::string& password = kPassword) {
  setup.Install({"192.0.2.50", "ana", password});
  return Wait(setup);
}

void Synchronize(const fs::path& root) {
  const auto config = sync::LoadConfig(root).value();
  const auto remote = sync::Connect(config.server);
  sync::Synchronize(root, *remote, config.key);
}

std::unique_ptr<sync::HomeServer> Serve(const fs::path& root) {
  auto server = sync::HomeServer::Create(root);
  sync::Joiner joiner(root, server->Invite());
  joiner.Create(kPassphrase, kCheap);
  joiner.Save();
  return server;
}

void Join(const fs::path& root, sync::HomeServer& server) {
  sync::Joiner joiner(root, server.Invite());
  joiner.Unlock(kPassphrase);
  joiner.Save();
}

// As the network would tell a device that looks for the server.
void Follow(const fs::path& phone, const fs::path& computer) {
  auto config = sync::LoadConfig(phone).value();
  config.server.url = sync::LoadConfig(computer)->server.url;
  sync::SaveConfig(phone, config);
}

bool IsEmpty(const fs::path& folder) {
  return !fs::exists(folder) || fs::is_empty(folder);
}

}  // namespace

TEST_CASE("an always-on device is set up in a computer with only ssh",
          "[sync]") {
  const Far far;
  const TemporaryDirectory computer;
  WriteTo(computer.Path() / "Plan.md", "one\n");
  ServerSetup setup(computer.Path(), {}, kCheap, far.Options());
  CHECK(setup.State().step == ServerStep::kCreate);
  setup.Create(kPassphrase);
  auto state = Wait(setup);
  REQUIRE(state.step == ServerStep::kRecovery);
  CHECK_FALSE(state.recovery_key.empty());
  CHECK_FALSE(state.may_leave);
  setup.ConfirmSaved();
  CHECK(setup.State().step == ServerStep::kPlace);
  CHECK(setup.State().recovery_key.empty());
  CHECK_FALSE(sync::LoadConfig(computer.Path()));

  state = Install(setup);
  INFO(state.error);
  REQUIRE(state.step == ServerStep::kDone);
  const auto config = sync::LoadConfig(computer.Path()).value();
  CHECK(config.server.url == "https://127.0.0.1:" + std::to_string(far.port));
  CHECK_FALSE(sync::Connect(config.server)->List().empty());
  CHECK_FALSE(sync::HomeServer::Resume(computer.Path()));
  // It is in use, so others may look for it.
  CHECK_FALSE(fs::exists(sync::WaitingFile(far.Data())));
  CHECK(IsPrivate(far.Data()));
  CHECK(far.Crontab().find("@reboot") != std::string::npos);

  const auto log = far.Log();
  CHECK(log.find("accept-new") != std::string::npos);
  CHECK(log.find(kPassword) == std::string::npos);
  CHECK(IsEmpty(mandua::CurrentPlaces().state / "asking"));

  // Nobody sets up a second one over it.
  const TemporaryDirectory other;
  ServerSetup second(other.Path(), {}, kCheap, far.Options());
  second.Create(kPassphrase);
  Wait(second);
  second.ConfirmSaved();
  CHECK(Install(second).problem == ServerProblem::kTaken);
  CHECK_FALSE(sync::Connect(config.server)->List().empty());
}

TEST_CASE("the server of a computer moves with its devices", "[sync]") {
  const Far far;
  const TemporaryDirectory computer;
  const TemporaryDirectory phone;
  WriteTo(computer.Path() / "Plan.md", "one\n");
  WriteTo(phone.Path() / "Shopping.md", "bread\n");
  auto home = Serve(computer.Path());
  Join(phone.Path(), *home);
  home.reset();
  // The app, which goes on meanwhile.
  sync::AutoSync app(sync::DeviceJob(computer.Path()), {}, false);
  app.Run();
  Synchronize(phone.Path());

  // The phone writes while the copy travels.
  bool wrote = false;
  ServerSetup* running = nullptr;
  ServerSetup setup(
      computer.Path(),
      [&] {
        if (wrote || running == nullptr) return;
        const auto state = running->State();
        if (state.stage != sync::ServerStage::kSending || state.percent != 100)
          return;
        wrote = true;
        WriteTo(phone.Path() / "Late.md", "meanwhile\n");
        Synchronize(phone.Path());
      },
      kCheap, far.Options());
  running = &setup;
  CHECK(setup.State().step == ServerStep::kPlace);
  const auto state = Install(setup);
  INFO(state.error);
  REQUIRE(state.step == ServerStep::kDone);
  CHECK(wrote);
  CHECK(Read(computer.Path() / "Late.md") == "meanwhile\n");

  // The one of before takes nothing, until whoever runs it looks.
  WriteTo(phone.Path() / "Shopping.md", "bread, milk\n");
  CHECK_THROWS(Synchronize(phone.Path()));
  app.Run();
  CHECK_THROWS(Synchronize(phone.Path()));
  Follow(phone.Path(), computer.Path());
  Synchronize(phone.Path());
  app.Run();
  CHECK(Read(computer.Path() / "Shopping.md") == "bread, milk\n");

  // Serving again would be with another key.
  const auto moved = sync::LoadConfig(computer.Path())->server.fingerprint;
  CHECK(sync::HomeServer::Create(computer.Path())->Invite().fingerprint !=
        moved);
}

TEST_CASE("the always-on device is updated where it is", "[sync]") {
  const Far far;
  const TemporaryDirectory computer;
  WriteTo(computer.Path() / "Plan.md", "one\n");
  Serve(computer.Path()).reset();
  {
    ServerSetup setup(computer.Path(), {}, kCheap, far.Options());
    REQUIRE(Install(setup).step == ServerStep::kDone);
  }
  Synchronize(computer.Path());
  const auto before = sync::LoadConfig(computer.Path())->server;
  const auto kept = Read(far.Programs() / "mandua-server");
  auto options = far.Options();
  const auto program = options.programs / "mandua-server";
  // Another program than the one of before, which does the same.
  const auto text = Read(program) + "# new\n";
  WriteProgram(program, text);
  ServerSetup update(computer.Path(), {}, kCheap, options,
                     sync::ServerPurpose::kUpdate);
  CHECK(update.State().step == ServerStep::kPlace);
  CHECK(update.State().problem == ServerProblem::kNone);
  CHECK(update.State().host == "127.0.0.1");
  CHECK(update.State().user == "ana");
  bool updated = false;
  std::string password = kPassword;

  SECTION("with a copy of its data") {
    updated = true;
  }
  SECTION("not with another password") {
    password = "correct horse";
  }
  SECTION("not with a program that does not run there") {
    WriteProgram(program, "#!/bin/sh\nexit 127\n");
  }
  SECTION("not with a program that does not start") {
    WriteProgram(program,
                 "#!/bin/sh\n[ $# = 0 ] && exit 2\n"
                 "echo broken >\"$1/server.sqlite\"\nexit 1\n");
  }
  SECTION("not without room for a copy") {
    far.Replace("cp", "exit 1");
  }
  SECTION("not one that is somewhere else") {
    auto config = sync::LoadConfig(computer.Path()).value();
    config.server.url = "https://192.0.2.7:" + std::to_string(far.port);
    sync::SaveConfig(computer.Path(), config);
  }
  const auto state = Install(update, password);
  INFO(state.error);
  CHECK((state.step == ServerStep::kDone) == updated);
  CHECK(state.error.empty() == updated);
  sync::SaveConfig(computer.Path(), [&] {
    auto config = sync::LoadConfig(computer.Path()).value();
    config.server = before;
    return config;
  }());
  CHECK(Read(far.Programs() / "mandua-server") == (updated ? text : kept));
  CHECK_FALSE(fs::exists(far.Programs().string() + ".new"));
  CHECK_FALSE(fs::exists(far.Programs().string() + ".old"));
  CHECK(far.Crontab().find("@reboot") != std::string::npos);
  if (updated) {
    CHECK(IsPrivate(far.Data().string() + "-before-update"));
  }
  // Whatever happened, it goes on with the same notes.
  WriteTo(computer.Path() / "Plan.md", "two\n");
  const auto until = std::chrono::steady_clock::now() + 20s;
  while (true) {
    try {
      Synchronize(computer.Path());
      break;
    } catch (const sync::Unreachable&) {
      REQUIRE(std::chrono::steady_clock::now() < until);
      std::this_thread::sleep_for(50ms);
    }
  }
  const auto remote = sync::Connect(before);
  CHECK_FALSE(remote->List().empty());
  CHECK(remote->BuildThere() == mandua::BuildStamp());
}

TEST_CASE("what fails in the other computer changes nothing here", "[sync]") {
  const Far far;
  const TemporaryDirectory computer;
  WriteTo(computer.Path() / "Plan.md", "one\n");
  auto home = Serve(computer.Path());
  Synchronize(computer.Path());
  const auto before = sync::LoadConfig(computer.Path())->server.url;
  auto options = far.Options();
  std::string password = kPassword;
  auto expected = ServerProblem::kOther;
  // Whether something was there before.
  bool held = false;
  SECTION("nobody answers") {
    far.Set("silent");
    expected = ServerProblem::kNoAnswer;
  }
  SECTION("another password") {
    password = "correct horse";
    expected = ServerProblem::kNotLetIn;
  }
  SECTION("another key") {
    far.Set("changed");
    expected = ServerProblem::kOtherKey;
  }
  SECTION("another processor") {
    far.Replace("uname",
                "if [ \"$1\" = -m ]; then echo aarch64; else echo Linux; fi");
    expected = ServerProblem::kUnsuitable;
  }
  SECTION("an old system") {
    far.Replace("getconf", "echo glibc 2.36");
    expected = ServerProblem::kUnsuitable;
  }
  SECTION("a server with data") {
    WriteTo(far.Data() / "server.sqlite", "of somebody");
    held = true;
    expected = ServerProblem::kTaken;
  }
  SECTION("a server in Docker") {
    far.Replace("docker", "echo 0123456789ab");
    expected = ServerProblem::kTaken;
  }
  SECTION("a port that is used") {
    options.port = std::stoi(before.substr(before.rfind(':') + 1));
  }
  SECTION("nothing to keep it running") {
    far.Replace("crontab", "exit 1");
    expected = ServerProblem::kUnsuitable;
  }
  SECTION("a program that does not run there") {
    WriteProgram(options.programs / "mandua-server", "#!/bin/sh\nexit 127\n");
  }
  SECTION("a firewall") {
    far.Set("address", "10.0.2.2");
    expected = ServerProblem::kUnreachable;
  }
  ServerSetup setup(computer.Path(), {}, kCheap, options);
  setup.Install({"10.0.2.2", "ana", password});
  const auto state = Wait(setup);
  INFO(state.error);
  CHECK(state.step == ServerStep::kPlace);
  CHECK(state.problem == expected);
  CHECK_FALSE(state.error.empty());

  CHECK(sync::LoadConfig(computer.Path())->server.url == before);
  WriteTo(computer.Path() / "Plan.md", "two\n");
  Synchronize(computer.Path());
  CHECK(far.Crontab().empty());
  CHECK_FALSE(fs::exists(far.Programs()));
  CHECK(fs::exists(far.Data()) == held);
  if (held) CHECK(Read(far.Data() / "server.sqlite") == "of somebody");
}

TEST_CASE("only the key of a computer installed anew is forgotten", "[sync]") {
  const Far far;
  const TemporaryDirectory computer;
  const auto known = mandua::CurrentPlaces().state / "known_hosts";
  WriteTo(known,
          "192.0.2.50 ssh-ed25519 old\n192.0.2.5 ssh-ed25519 other\n"
          "[192.0.2.50]:2222 ssh-ed25519 third\n192.0.2.50 ssh-rsa old\n");
  Serve(computer.Path()).reset();
  ServerSetup setup(computer.Path(), {}, kCheap, far.Options());
  setup.Install({"192.0.2.50", "ana", "wrong"});
  Wait(setup);
  CHECK(Read(known).find("old") != std::string::npos);
  CHECK(far.Log().find(".ssh/known_hosts") != std::string::npos);
  setup.Install({"192.0.2.50", "ana", "wrong", true});
  Wait(setup);
  CHECK(Read(known) ==
        "192.0.2.5 ssh-ed25519 other\n[192.0.2.50]:2222 ssh-ed25519 third\n");
  const auto log = far.Log();
  const auto last = log.rfind("UserKnownHostsFile");
  CHECK(log.find(".ssh/known_hosts", last) == std::string::npos);
  fs::remove(known);
}

TEST_CASE("giving up leaves both computers as they were", "[sync]") {
  const Far far;
  const TemporaryDirectory computer;
  {
    ServerSetup setup(computer.Path(), {}, kCheap, far.Options());
    setup.Create(kPassphrase);
    Wait(setup);
    setup.ConfirmSaved();
    far.Set("slow");
    setup.Install({"192.0.2.50", "ana", kPassword});
    std::this_thread::sleep_for(100ms);
    const auto before = std::chrono::steady_clock::now();
    setup.Cancel();
    far.Unset("slow");
    const auto state = Wait(setup);
    CHECK(std::chrono::steady_clock::now() - before < 5s);
    CHECK(state.problem == ServerProblem::kCancelled);
    CHECK(state.step == ServerStep::kPlace);
  }
  CHECK_FALSE(sync::LoadConfig(computer.Path()));
  CHECK_FALSE(sync::FindServed(computer.Path()));
  CHECK(IsEmpty(mandua::CurrentPlaces().state / "served"));
  CHECK_FALSE(fs::exists(far.Data()));
}

TEST_CASE("what another try left is put aside", "[sync]") {
  const Far far;
  const TemporaryDirectory computer;
  const auto home = Serve(computer.Path());
  WriteTo(sync::WaitingFile(far.Data()), "another\n");
  WriteTo(far.Data() / "server.sqlite", "of another try");
  ServerSetup setup(computer.Path(), {}, kCheap, far.Options());
  const auto state = Install(setup);
  INFO(state.error);
  REQUIRE(state.step == ServerStep::kDone);
  int kept = 0;
  for (const auto& each : fs::directory_iterator(far.Home())) {
    if (Read(each.path() / "server.sqlite") == "of another try") ++kept;
  }
  CHECK(kept == 1);
}

TEST_CASE("a folder with an always-on device gets no other", "[sync]") {
  const Far far;
  const TemporaryDirectory computer;
  const auto home = Serve(computer.Path());
  auto config = sync::LoadConfig(computer.Path()).value();
  config.server.url = "https://192.0.2.5:8787";
  sync::SaveConfig(computer.Path(), config);
  ServerSetup setup(computer.Path(), {}, kCheap, far.Options());
  CHECK(Install(setup).problem == ServerProblem::kHasOne);
  CHECK(far.Log().empty());
}

TEST_CASE("a server that is moving takes nothing, and then goes on", "[sync]") {
  const TemporaryDirectory computer;
  auto home = Serve(computer.Path());
  WriteTo(computer.Path() / "Plan.md", "one\n");
  const auto served = sync::FindServed(computer.Path()).value();
  const auto database = sync::ServerDatabase(sync::ServedData(served.name));
  {
    const sync::Held held(database);
    CHECK_THROWS(Synchronize(computer.Path()));
    CHECK(sync::Held::Is(database));
  }
  CHECK_NOTHROW(Synchronize(computer.Path()));
  {
    // The program is killed meanwhile.
    sync::Held held(database);
    held.Keep();
  }
  home.reset();
  home = sync::HomeServer::Resume(computer.Path());
  REQUIRE(home);
  WriteTo(computer.Path() / "Plan.md", "two\n");
  CHECK_NOTHROW(Synchronize(computer.Path()));
}

#endif
#endif
