// Run by tests/always_on.sh, which has another computer for it.
#if defined(__linux__) && !defined(__ANDROID__)

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <thread>

#include <catch2/catch_test_macros.hpp>

#include "mandua/sync/auto_sync.h"
#include "mandua/sync/home_server.h"
#include "mandua/sync/http.h"
#include "mandua/sync/joiner.h"
#include "mandua/sync/server_setup.h"
#include "mandua/sync/sync.h"

#include "test_directory.h"

namespace {

using namespace std::chrono_literals;
namespace fs = std::filesystem;
namespace sync = mandua::sync;
using sync::ServerProblem;

constexpr mandua::sync::KdfCost kCheap{1, 8U << 10U};

std::string Given(const char* name) {
  const char* value = std::getenv(name);
  REQUIRE(value != nullptr);
  return value;
}

std::string Read(const fs::path& file) {
  std::ifstream input(file);
  return {std::istreambuf_iterator<char>(input), {}};
}

// Has the script do something to the other computer.
void Ask(const std::string& what) {
  const auto file = fs::path(Given("ALWAYS_ON_ASK")) / what;
  std::ofstream(file) << "";
  const auto until = std::chrono::steady_clock::now() + 90s;
  while (fs::exists(file)) {
    REQUIRE(std::chrono::steady_clock::now() < until);
    std::this_thread::sleep_for(50ms);
  }
}

sync::ServerSetupState Install(
    const fs::path& root, const std::string& password,
    sync::ServerPurpose purpose = sync::ServerPurpose::kSetUp,
    const fs::path& programs = {}, bool anew = false) {
  sync::ServerSetupOptions options;
  options.programs =
      programs.empty() ? fs::path(Given("ALWAYS_ON_PROGRAMS")) : programs;
  sync::ServerSetup setup(root, {}, kCheap, options, purpose);
  setup.Install({Given("ALWAYS_ON_HOST"), "ana", password, anew});
  const auto until = std::chrono::steady_clock::now() + 120s;
  while (setup.State().busy) {
    REQUIRE(std::chrono::steady_clock::now() < until);
    std::this_thread::sleep_for(20ms);
  }
  return setup.State();
}

void Synchronize(const fs::path& root) {
  const auto config = sync::LoadConfig(root).value();
  const auto remote = sync::Connect(config.server);
  sync::Synchronize(root, *remote, config.key);
}

// Once it answers.
void SynchronizeSoon(const fs::path& root) {
  const auto until = std::chrono::steady_clock::now() + 60s;
  while (true) {
    try {
      Synchronize(root);
      break;
    } catch (const sync::Unreachable&) {
      REQUIRE(std::chrono::steady_clock::now() < until);
      std::this_thread::sleep_for(500ms);
    }
  }
}

}  // namespace

TEST_CASE("the app sets up an always-on device over ssh", "[.always-on]") {
  const auto password = Given("ALWAYS_ON_PASSWORD");
  const TemporaryDirectory computer;
  const TemporaryDirectory phone;
  std::ofstream(computer.Path() / "Plan.md") << "one\n";
  std::string port;
  {
    const auto home = sync::HomeServer::Create(computer.Path());
    sync::Joiner first(computer.Path(), home->Invite());
    first.Create("correct horse", kCheap);
    first.Save();
    auto access = home->Invite();
    port = access.url.substr(access.url.rfind(':'));
    access.url = "https://" + sync::AddressHere() + port;
    sync::Joiner second(phone.Path(), access);
    second.Unlock("correct horse");
    second.Save();
  }
  sync::AutoSync app(sync::DeviceJob(computer.Path()), {}, false);
  app.Run();
  Synchronize(phone.Path());
  const auto before = sync::LoadConfig(computer.Path())->server;

  auto state = Install(computer.Path(), "another one");
  INFO(state.error);
  CHECK(state.problem == ServerProblem::kNotLetIn);

  // This computer, which still serves, answers to who looks for its key. That
  // is not the other one answering.
  Ask("block");
  state = Install(computer.Path(), password);
  INFO(state.error);
  CHECK(state.problem == ServerProblem::kUnreachable);
  CHECK(sync::LoadConfig(computer.Path())->server.url == before.url);
  Ask("check-nothing-left");
  Ask("unblock");

  state = Install(computer.Path(), password);
  INFO(state.error);
  REQUIRE(state.step == sync::ServerStep::kDone);
  const auto now = sync::LoadConfig(computer.Path())->server;
  CHECK(now.url != before.url);
  CHECK(now.url.ends_with(port));
  CHECK(now.fingerprint == before.fingerprint);
  app.Run();

  // The phone does nothing: it finds the same server in another place.
  std::ofstream(phone.Path() / "Shopping.md") << "bread\n";
  Synchronize(phone.Path());
  CHECK(sync::LoadConfig(phone.Path())->server.url == now.url);
  app.Run();
  CHECK(Read(computer.Path() / "Shopping.md") == "bread\n");

  // It starts with that computer, and nobody enters it.
  Ask("restart");
  SynchronizeSoon(phone.Path());
  std::ofstream(phone.Path() / "Shopping.md") << "bread, milk\n";
  Synchronize(phone.Path());
  app.Run();
  CHECK(Read(computer.Path() / "Shopping.md") == "bread, milk\n");

  // One that does not start gives its place back to the one of before.
  const auto update = sync::ServerPurpose::kUpdate;
  const TemporaryDirectory broken;
  fs::create_directory(broken.Path() / "lib");
  for (const char* library : {"lib/libmandua.so", "lib/libmandua_reach.so"}) {
    std::ofstream(broken.Path() / library) << "";
  }
  std::ofstream(broken.Path() / "mandua-server")
      << "#!/bin/sh\n[ $# = 0 ] && exit 2\necho broken >\"$1/server.sqlite\"\n"
         "exit 1\n";
  state = Install(computer.Path(), password, update, broken.Path());
  INFO(state.error);
  CHECK(state.step == sync::ServerStep::kPlace);
  CHECK_FALSE(state.error.empty());
  std::ofstream(phone.Path() / "Shopping.md") << "bread, milk, tea\n";
  SynchronizeSoon(phone.Path());

  state = Install(computer.Path(), password, update);
  INFO(state.error);
  REQUIRE(state.step == sync::ServerStep::kDone);
  app.Run();
  CHECK(Read(computer.Path() / "Shopping.md") == "bread, milk, tea\n");

  // It is not replaced by other notes, and nobody can pose as it.
  const TemporaryDirectory other;
  {
    const auto home = sync::HomeServer::Create(other.Path());
    sync::Joiner joiner(other.Path(), home->Invite());
    joiner.Create("correct horse", kCheap);
    joiner.Save();
  }
  CHECK(Install(other.Path(), password).problem == ServerProblem::kTaken);
  Ask("change-key");
  CHECK(Install(other.Path(), password).problem == ServerProblem::kOtherKey);
  // Unless somebody says that it was installed anew. Then that key is kept.
  const auto setup = sync::ServerPurpose::kSetUp;
  CHECK(Install(other.Path(), password, setup, {}, true).problem ==
        ServerProblem::kTaken);
  CHECK(Install(other.Path(), password).problem == ServerProblem::kTaken);
  Synchronize(phone.Path());
}

#endif
