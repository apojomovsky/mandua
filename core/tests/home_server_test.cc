#include "mandua/sync/home_server.h"

#ifdef __linux__
#include <sys/resource.h>
#endif

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <thread>

#include <catch2/catch_test_macros.hpp>

#include "mandua/places.h"
#include "mandua/sync/auto_sync.h"
#include "mandua/sync/data_directory.h"
#include "mandua/sync/http.h"
#include "mandua/sync/joiner.h"
#include "mandua/sync/pairing.h"
#include "mandua/sync/server_store.h"
#include "mandua/sync/sync.h"

#include "crowd.h"
#include "sync/finder.h"
#include "test_directory.h"
#include "test_server.h"

namespace {

using namespace std::chrono_literals;
namespace fs = std::filesystem;
namespace sync = mandua::sync;

constexpr const char* kPassphrase = "correct horse";

// Makes this computer serve a folder, as the first time.
std::unique_ptr<sync::HomeServer> Begin(const fs::path& root) {
  auto server = sync::HomeServer::Create(root);
  sync::Joiner joiner(root, server->Invite());
  CHECK_FALSE(joiner.HasVault());
  CHECK_FALSE(joiner.Create(kPassphrase, {1, 8U << 10U}).empty());
  joiner.Save();
  return server;
}

void Synchronize(const fs::path& root) {
  const auto config = sync::LoadConfig(root).value();
  const auto remote = sync::Connect(config.server);
  sync::Synchronize(root, *remote, config.key);
}

}  // namespace

TEST_CASE("a computer serves its notes without another device", "[sync]") {
  const TemporaryDirectory computer;
  const TemporaryDirectory phone;
  std::ofstream(computer.Path() / "Plan.md") << "one\n";
  const auto server = Begin(computer.Path());
  Synchronize(computer.Path());

  sync::Doorkeeper doorkeeper(computer.Path(), kPassphrase);
  sync::PairingHost host("127.0.0.1");
  sync::PairingVisit visit(host.Offer(1min));
  const auto number = visit.Ask("Pixel");
  const auto network = sync::AddressHere();
  if (network.empty() || network.starts_with("127.")) {
    // It is not told an address that would lead to itself.
    CHECK_THROWS(host.Enter(number, [&](const auto& guest) {
      return doorkeeper.Admit(guest);
    }));
    return;
  }
  CHECK(host.Enter(number, [&](const auto& guest) {
    return doorkeeper.Admit(guest);
  }));
  visit.Enter(phone.Path())->Save();
  CHECK(sync::LoadConfig(phone.Path())
            ->server.url.starts_with("https://" + network + ":"));
  Synchronize(phone.Path());
  CHECK(fs::exists(phone.Path() / "Plan.md"));
}

TEST_CASE("one program at a time serves the notes, always at the same port",
          "[sync]") {
  const TemporaryDirectory computer;
  CHECK_FALSE(sync::HomeServer::Resume(computer.Path()));
  auto first = Begin(computer.Path());
  const auto url = first->Invite().url;
  CHECK_FALSE(sync::HomeServer::Resume(computer.Path()));
  first.reset();
  CHECK_THROWS(Synchronize(computer.Path()));
  const auto second = sync::HomeServer::Resume(computer.Path());
  REQUIRE(second);
  CHECK(second->Invite().url == url);
  Synchronize(computer.Path());
}

TEST_CASE("what was begun and not finished is used again", "[sync]") {
  const TemporaryDirectory computer;
  const auto before = sync::HomeServer::Create(computer.Path())->Invite();
  CHECK_FALSE(sync::HomeServer::Resume(computer.Path()));
  const auto server = Begin(computer.Path());
  CHECK(server->Invite().url == before.url);
  CHECK(server->Invite().fingerprint == before.fingerprint);
}

TEST_CASE("synchronizing starts the server of this computer", "[sync]") {
  const TemporaryDirectory computer;
  Begin(computer.Path()).reset();
  std::ofstream(computer.Path() / "Plan.md") << "one\n";
  {
    sync::AutoSync one(sync::DeviceJob(computer.Path()), {}, false);
    CHECK(one.Run()->uploaded.size() == 1);
    // Another program uses the one that runs, and goes on when it ends.
    sync::AutoSync other(sync::DeviceJob(computer.Path()), {}, false);
    CHECK(other.Run().has_value());
  }
  sync::AutoSync later(sync::DeviceJob(computer.Path()), {}, false);
  CHECK(later.Run().has_value());
}

TEST_CASE("a folder that goes to another server is not served any more",
          "[sync]") {
  const TemporaryDirectory computer;
  Begin(computer.Path()).reset();
  sync::AutoSync app(sync::DeviceJob(computer.Path()), {}, false);
  CHECK(app.Run().has_value());
  CHECK_THROWS(sync::HomeServer::Create(computer.Path()));

  TestServer other;
  other.Connect(computer.Path(), kPassphrase);
  CHECK(app.Run().has_value());
  CHECK_FALSE(sync::HomeServer::Resume(computer.Path()));
  // Nobody has it now.
  CHECK_NOTHROW(sync::HomeServer::Create(computer.Path()));
}

TEST_CASE("a folder from another computer serves nothing here", "[sync]") {
  const TemporaryDirectory computer;
  const TemporaryDirectory copy;
  const auto server = Begin(computer.Path());
  fs::copy(computer.Path(), copy.Path(),
           fs::copy_options::recursive | fs::copy_options::overwrite_existing);
  mandua::SetPlaces([] {
    auto places = mandua::CurrentPlaces();
    places.state /= "other";
    return places;
  }());
  CHECK_FALSE(sync::HomeServer::Resume(copy.Path()));
  mandua::SetPlaces([] {
    auto places = mandua::CurrentPlaces();
    places.state = places.state.parent_path();
    return places;
  }());
}

TEST_CASE("only who knows a server finds it", "[sync]") {
  const std::string fingerprint(32, '\x17');
  const std::string here = "127.0.0.1";
  const TemporaryDirectory folder;
  // A port that is free for both, most likely.
  const auto url = sync::HomeServer::Create(folder.Path())->Invite().url;
  const int port = std::stoi(url.substr(url.rfind(':') + 1));
  CHECK_FALSE(sync::FindAtHome(fingerprint, port, 60ms, here));
  {
    const sync::Beacon beacon(fingerprint, port);
    CHECK(sync::FindAtHome(fingerprint, port, 3s, here) == here);
    CHECK_FALSE(sync::FindAtHome(std::string(32, '\x18'), port, 60ms, here));
    // A second one cannot listen, which is no failure.
    const sync::Beacon other(fingerprint, port);
  }
  CHECK_FALSE(sync::FindAtHome(fingerprint, port, 60ms, here));
}

TEST_CASE("a device finds the computer again when its address changes",
          "[sync]") {
  const auto network = sync::AddressHere();
  if (network.empty() || network.starts_with("127.")) {
    SKIP("There is no network here");
  }
  const TemporaryDirectory computer;
  const TemporaryDirectory phone;
  const auto server = Begin(computer.Path());
  auto access = server->Invite();
  const auto port = access.url.substr(access.url.rfind(':'));
  access.url = "https://" + network + port;
  sync::Joiner joiner(phone.Path(), access);
  joiner.Unlock(kPassphrase);
  joiner.Save();

  auto config = sync::LoadConfig(phone.Path()).value();
  config.server.url = "https://10.0.2.2" + port;
  sync::SaveConfig(phone.Path(), config);
  Synchronize(phone.Path());
  CHECK(sync::LoadConfig(phone.Path())->server.url ==
        "https://" + network + port);
}

TEST_CASE("an always-on device is found once somebody uses it", "[sync]") {
  const std::string here = "127.0.0.1";
  const TemporaryDirectory directory;
  const auto waiting = sync::WaitingFile(directory.Path());
  std::ofstream(waiting) << "";
  sync::ServerStore store(sync::ServerDatabase(directory.Path()));
  store.KeepRelays({});
  const auto identity = store.GetIdentity();
  const auto fingerprint = sync::Fingerprint(identity);
  sync::HttpServer server(store, identity);
  const int port = server.Bind("0.0.0.0", 0);
  server.LetItBeFound(waiting);
  std::thread serving([&server] {
    server.Serve();
  });
  server.WaitUntilReady();

  const auto invitation = sync::NewInvitation();
  store.Invite(invitation);
  const sync::ServerAccess access{"https://127.0.0.1:" + std::to_string(port),
                                  invitation, false, fingerprint};
  // Looking is not using it, and neither is asking without being known.
  auto stranger = access;
  stranger.token = sync::NewInvitation();
  CHECK_THROWS(sync::Connect(stranger)->Invite(sync::NewInvitation()));
  const TemporaryDirectory folder;
  sync::Joiner joiner(folder.Path(), access);
  CHECK_FALSE(joiner.HasVault());
  CHECK_FALSE(sync::FindAtHome(fingerprint, port, 300ms, here));
  CHECK(fs::exists(waiting));

  joiner.Create(kPassphrase, {1, 8U << 10U});
  CHECK(sync::FindAtHome(fingerprint, port, 3s, here) == here);
  CHECK_FALSE(fs::exists(waiting));
  server.Stop();
  serving.join();
}

TEST_CASE("serving ends at once, also with devices connected", "[sync]") {
  const TemporaryDirectory computer;
  auto server = Begin(computer.Path());
  const auto config = sync::LoadConfig(computer.Path()).value();
  const auto idle = sync::Connect(config.server);
  CHECK(idle->Vault());
  const auto waits = sync::Connect(config.server);
  std::thread waiting([&waits] {
    try {
      static_cast<void>(waits->WaitForChange(1000));
    } catch (const std::exception&) {
      // It was cut off.
    }
  });
  const auto before = std::chrono::steady_clock::now();
  server.reset();
  CHECK(std::chrono::steady_clock::now() - before < 2s);
  waiting.join();
}

#ifdef __linux__
TEST_CASE("strangers leave files to a program that serves its notes",
          "[sync]") {
  // The strangers are in this program too, and take files of it.
  rlimit limit = {};
  REQUIRE(getrlimit(RLIMIT_NOFILE, &limit) == 0);
  const rlimit usual = limit;
  limit.rlim_cur = std::min<rlim_t>(limit.rlim_max, 4096);
  REQUIRE(setrlimit(RLIMIT_NOFILE, &limit) == 0);
  const auto files = [] {
    return std::distance(fs::directory_iterator("/proc/self/fd"), {});
  };
  const TemporaryDirectory computer;
  const auto server = sync::HomeServer::Create(computer.Path());
  const auto url = server->Invite().url;
  const auto before = files();
  constexpr int many = 900;
  const Crowd crowd(std::stoi(url.substr(url.rfind(':') + 1)), many);
  std::ptrdiff_t most = 0;
  for (int i = 0; i < 100; ++i) {
    most = std::max(most, files() - before - many);
    std::this_thread::sleep_for(10ms);
  }
  setrlimit(RLIMIT_NOFILE, &usual);
  // A program may have 1024.
  CHECK(most < 600);
}
#endif

TEST_CASE("a port that a server has is not given to another", "[sync]") {
  const TestServer first;
  const TemporaryDirectory directory;
  sync::ServerStore store(directory.Path() / "server.sqlite");
  sync::HttpServer second(store, sync::NewIdentity());
  // Otherwise the devices would reach now one, now the other.
  CHECK_THROWS(second.Bind("127.0.0.1", first.port));
  CHECK_THROWS(second.Bind("0.0.0.0", first.port));
}
