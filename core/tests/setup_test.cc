#include "mandua/sync/setup.h"

#include <chrono>
#include <string>
#include <thread>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers.hpp>
#include <catch2/matchers/catch_matchers_exception.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include "mandua/files.h"
#include "mandua/settings.h"
#include "mandua/sync/computer_connection.h"

#include "known_server.h"
#include "test_directory.h"

namespace {

using Catch::Matchers::ContainsSubstring;
using Catch::Matchers::MessageMatches;
using mandua::sync::Setup;
using mandua::sync::SetupState;
using mandua::sync::SetupStep;

constexpr mandua::sync::KdfCost kCheap{1, 8U << 10U};
constexpr const char* kPassphrase = "correct horse";

SetupState Wait(const Setup& setup) {
  for (int i = 0; i < 2000 && setup.State().busy; ++i) {
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
  REQUIRE_FALSE(setup.State().busy);
  return setup.State();
}

// Creates the vault of a server from a folder.
void Found(TestServer& server, const std::filesystem::path& root) {
  Setup setup(root, {}, kCheap);
  setup.Join(server.Code());
  REQUIRE(Wait(setup).step == SetupStep::kCreate);
  setup.Create(kPassphrase, kPassphrase);
  REQUIRE(Wait(setup).configured);
  setup.ConfirmSaved();
  REQUIRE(setup.State().step == SetupStep::kDone);
}

mandua::sync::Report Synchronize(const std::filesystem::path& root) {
  const auto config = mandua::sync::LoadConfig(root);
  REQUIRE(config);
  const auto remote = mandua::sync::Connect(config->server);
  return mandua::sync::Synchronize(root, *remote, config->key);
}

}  // namespace

TEST_CASE("setup: a first device creates the vault and another joins it") {
  TestServer server;
  const TemporaryDirectory first;
  const TemporaryDirectory second;
  {
    Setup setup(first.Path(), {}, kCheap);
    setup.Join("  " + server.Code() + "\n");
    REQUIRE(Wait(setup).step == SetupStep::kCreate);
    setup.Create(kPassphrase, "correct house");
    CHECK_THAT(setup.State().error, ContainsSubstring("differ"));
    setup.Create("short", "short");
    CHECK_THAT(Wait(setup).error, ContainsSubstring("8 characters"));
    CHECK(setup.State().may_leave);
    setup.Create(kPassphrase, kPassphrase);
    CHECK_FALSE(setup.State().may_leave);
    const auto created = Wait(setup);
    CHECK(created.step == SetupStep::kRecovery);
    CHECK_FALSE(created.recovery_key.empty());
    CHECK_FALSE(created.may_leave);
    CHECK(created.configured);
    setup.ConfirmSaved();
    CHECK(setup.State().step == SetupStep::kDone);
    CHECK(setup.State().recovery_key.empty());
    CHECK(setup.State().may_leave);
  }
  mandua::WriteFileAtomically(first.Path() / "a.md", "a");
  Synchronize(first.Path());

  Setup setup(second.Path());
  setup.Join(server.Code());
  CHECK(Wait(setup).step == SetupStep::kUnlock);
  CHECK_FALSE(setup.State().combines);
  setup.Unlock("wrong horse");
  CHECK_THAT(Wait(setup).error, ContainsSubstring("not the passphrase"));
  CHECK(setup.State().step == SetupStep::kUnlock);
  CHECK_FALSE(mandua::sync::LoadConfig(second.Path()));
  setup.Unlock(kPassphrase);
  CHECK(Wait(setup).step == SetupStep::kDone);
  CHECK(setup.State().error.empty());
  CHECK(Synchronize(second.Path()).downloaded.size() == 1);

  // Each device has a credential of its own, and any can invite.
  const TemporaryDirectory third;
  Setup next(third.Path());
  const auto code = mandua::sync::InviteDevice(second.Path());
  next.Join(code);
  CHECK(Wait(next).step == SetupStep::kUnlock);
  next.Unlock(kPassphrase);
  CHECK(Wait(next).step == SetupStep::kDone);
  CHECK(mandua::sync::LoadConfig(third.Path())->server.token !=
        mandua::sync::LoadConfig(second.Path())->server.token);

  // The code served for one.
  const TemporaryDirectory fourth;
  Setup late(fourth.Path());
  late.Join(code);
  if (Wait(late).step == SetupStep::kUnlock) late.Unlock(kPassphrase);
  CHECK_THAT(Wait(late).error, ContainsSubstring("was used already"));
  CHECK_FALSE(mandua::sync::LoadConfig(fourth.Path()));
}

TEST_CASE("setup: it tells when two sets of notes will be combined") {
  TestServer server;
  const TemporaryDirectory first;
  const TemporaryDirectory second;
  mandua::WriteFileAtomically(first.Path() / "a.md", "a");
  mandua::WriteFileAtomically(second.Path() / "b.md", "b");
  Found(server, first.Path());
  Synchronize(first.Path());

  Setup setup(second.Path());
  setup.Join(server.Code());
  CHECK(Wait(setup).combines);
  setup.Unlock(kPassphrase);
  REQUIRE(Wait(setup).configured);
  Synchronize(second.Path());
  CHECK(std::filesystem::exists(second.Path() / "a.md"));
  CHECK(std::filesystem::exists(second.Path() / "b.md"));
}

TEST_CASE("setup: a new address of the same server needs no passphrase") {
  TestServer server;
  const TemporaryDirectory folder;
  mandua::WriteFileAtomically(folder.Path() / "a.md", "a");
  Found(server, folder.Path());
  Synchronize(folder.Path());

  auto moved = mandua::sync::ParseConnectionCode(server.Code());
  moved.url = "https://localhost:" + std::to_string(server.port);
  Setup setup(folder.Path());
  setup.Connect(moved);
  CHECK(Wait(setup).step == SetupStep::kDone);
  CHECK(mandua::sync::LoadConfig(folder.Path())->server.url == moved.url);
  CHECK(Synchronize(folder.Path()).uploaded.empty());
}

TEST_CASE("setup: what goes wrong with the server is told apart") {
  TestServer server;
  const TemporaryDirectory folder;
  Setup setup(folder.Path());

  setup.Join(server.Code().substr(0, 40));
  CHECK_FALSE(setup.State().busy);
  CHECK_FALSE(setup.State().error.empty());

  auto access = server.Access();
  access.token = std::string(access.token.size(), 'x');
  setup.Connect(access);
  CHECK_THAT(Wait(setup).error, ContainsSubstring("does not know this one"));

  access = server.Access();
  access.fingerprint = std::string(32, 'x');
  setup.Connect(access);
  CHECK_THAT(Wait(setup).error, ContainsSubstring("Another device answers"));

  server.Stop();
  setup.Join(server.Code());
  CHECK_THAT(Wait(setup).error, ContainsSubstring("Is it running"));
  CHECK(setup.State().step == SetupStep::kServer);
  CHECK_FALSE(mandua::sync::LoadConfig(folder.Path()));
}

TEST_CASE("setup: after version 0.1.0 only the passphrase is asked for") {
  TestServer server;
  const TemporaryDirectory folder;
  Found(server, folder.Path());
  auto config = mandua::sync::LoadConfig(folder.Path()).value();
  config.key.joining.clear();
  config.key.membership.clear();
  mandua::sync::SaveConfig(folder.Path(), config);
  CHECK_THROWS_AS(Synchronize(folder.Path()), mandua::sync::Outdated);

  Setup setup(folder.Path());
  REQUIRE(setup.State().step == SetupStep::kUnlock);
  CHECK(mandua::sync::TextOf(setup.State()).title ==
        "Enter your passphrase once");
  setup.Unlock("wrong horse");
  CHECK_THAT(Wait(setup).error, ContainsSubstring("not the passphrase"));
  setup.Unlock(kPassphrase);
  CHECK(Wait(setup).step == SetupStep::kDone);
  Synchronize(folder.Path());
  CHECK(Setup(folder.Path()).State().step == SetupStep::kServer);
}

TEST_CASE("setup: the recovery key survives a folder that cannot be written") {
  TestServer server;
  const TemporaryDirectory folder;
  Setup setup(folder.Path(), {}, kCheap);
  setup.Join(server.Code());
  REQUIRE(Wait(setup).step == SetupStep::kCreate);
  // A file where the directory of the configuration goes.
  mandua::WriteFileAtomically(folder.Path() / ".mandua", "");
  setup.Create(kPassphrase, kPassphrase);
  CHECK(Wait(setup).step == SetupStep::kRecovery);
  CHECK_FALSE(setup.State().recovery_key.empty());
  CHECK_FALSE(setup.State().error.empty());
  CHECK_FALSE(setup.State().configured);
  setup.ConfirmSaved();
  CHECK(setup.State().step == SetupStep::kRecovery);
  CHECK(setup.State().may_leave);
  std::filesystem::remove(folder.Path() / ".mandua");
  setup.ConfirmSaved();
  CHECK(setup.State().step == SetupStep::kDone);
  CHECK(mandua::sync::LoadConfig(folder.Path()));
}

TEST_CASE("setup: another device needs a folder set up with a code") {
  const TemporaryDirectory folder;
  CHECK_THROWS_MATCHES(
      mandua::sync::InviteDevice(folder.Path()), std::runtime_error,
      MessageMatches(ContainsSubstring("Connect an always-on device first")));
  mandua::sync::SaveConfig(folder.Path(),
                           {{"https://notes.example.org", "0123456789abcdef"},
                            {"vault", std::string(32, 'k')}});
  CHECK_THROWS_MATCHES(mandua::sync::InviteDevice(folder.Path()),
                       std::runtime_error,
                       MessageMatches(ContainsSubstring("without a code")));
}

TEST_CASE("setup: it is offered to new folders only") {
  const TemporaryDirectory folder;
  CHECK(mandua::sync::OffersSetup(folder.Path()));
  auto settings = mandua::LoadSettings(folder.Path());
  mandua::SaveSettings(folder.Path(), settings);
  CHECK(mandua::sync::OffersSetup(folder.Path()));

  mandua::WriteFileAtomically(folder.Path() / "a.md", "a");
  CHECK_FALSE(mandua::sync::OffersSetup(folder.Path()));
  std::filesystem::remove(folder.Path() / "a.md");
  settings.started_fresh = true;
  mandua::SaveSettings(folder.Path(), settings);
  CHECK_FALSE(mandua::sync::OffersSetup(folder.Path()));

  const TemporaryDirectory other;
  mandua::sync::SaveConfig(other.Path(),
                           {{"https://notes.example.org", "0123456789abcdef"},
                            {"vault", std::string(32, 'k')}});
  CHECK_FALSE(mandua::sync::OffersSetup(other.Path()));
}

TEST_CASE("synchronizing tells how many files are done") {
  KnownServer server;
  const TemporaryDirectory first;
  const TemporaryDirectory second;
  Found(server, first.Path());
  for (const char* name : {"a.md", "b.md", "c.md"}) {
    mandua::WriteFileAtomically(first.Path() / name, name);
  }
  const auto remote = mandua::sync::Connect(server.Access());
  const auto key = mandua::sync::LoadConfig(first.Path())->key;
  std::vector<std::string> told;
  const auto listen = [&](const mandua::sync::Progress& progress) {
    told.push_back((progress.sending ? "send " : "receive ") +
                   std::to_string(progress.done) + "/" +
                   std::to_string(progress.total));
  };
  mandua::sync::Synchronize(first.Path(), *remote, key, listen);
  CHECK(told == std::vector<std::string>{"send 0/3", "send 1/3", "send 2/3"});
  told.clear();
  mandua::sync::Synchronize(second.Path(), *remote, key, listen);
  CHECK(told ==
        std::vector<std::string>{"receive 0/3", "receive 1/3", "receive 2/3"});
}

TEST_CASE("setup: whoever was taken out before updating can give a code") {
  TestServer server;
  const TemporaryDirectory folder;
  Found(server, folder.Path());
  // As version 0.1.0 left it, which the server forgot since.
  auto config = mandua::sync::LoadConfig(folder.Path()).value();
  config.key.joining.clear();
  config.key.membership.clear();
  mandua::sync::SaveConfig(folder.Path(), config);
  mandua::sql::Execute(
      OpenBeside(server.directory.Path() / "server.sqlite").get(),
      "DELETE FROM devices");

  Setup setup(folder.Path(), {}, kCheap);
  REQUIRE(setup.State().step == SetupStep::kUnlock);
  setup.Unlock(kPassphrase);
  const auto refused = Wait(setup);
  CHECK(refused.step == SetupStep::kServer);
  CHECK_FALSE(refused.error.empty());
  setup.Join(server.Code());
  REQUIRE(Wait(setup).step == SetupStep::kUnlock);
  setup.Unlock(kPassphrase);
  CHECK(Wait(setup).step == SetupStep::kDone);
  Synchronize(folder.Path());
}

TEST_CASE("setup: a code that was used never leads to the passphrase") {
  TestServer server;
  const TemporaryDirectory first;
  Found(server, first.Path());
  const auto code = mandua::sync::InviteDevice(first.Path());
  const TemporaryDirectory second;
  {
    Setup setup(second.Path(), {}, kCheap);
    setup.Join(code);
    REQUIRE(Wait(setup).step == SetupStep::kUnlock);
    setup.Unlock(kPassphrase);
    REQUIRE(Wait(setup).step == SetupStep::kDone);
  }
  const TemporaryDirectory third;
  Setup setup(third.Path(), {}, kCheap);
  setup.Join(code);
  const auto refused = Wait(setup);
  CHECK(refused.step == SetupStep::kServer);
  CHECK_THAT(refused.error, ContainsSubstring("was used already") &&
                                ContainsSubstring("Ask the other device"));
  setup.Join(mandua::sync::InviteDevice(first.Path()));
  CHECK(Wait(setup).step == SetupStep::kUnlock);
}

TEST_CASE("setup: a code used by another meanwhile leads back to the code") {
  TestServer server;
  const TemporaryDirectory first;
  Found(server, first.Path());
  const auto code = mandua::sync::InviteDevice(first.Path());
  const TemporaryDirectory second;
  const TemporaryDirectory third;
  Setup slow(second.Path(), {}, kCheap);
  slow.Join(code);
  REQUIRE(Wait(slow).step == SetupStep::kUnlock);
  Setup quick(third.Path(), {}, kCheap);
  quick.Join(code);
  REQUIRE(Wait(quick).step == SetupStep::kUnlock);
  quick.Unlock(kPassphrase);
  REQUIRE(Wait(quick).step == SetupStep::kDone);

  slow.Unlock(kPassphrase);
  CHECK(Wait(slow).step == SetupStep::kServer);
  CHECK_THAT(slow.State().error, ContainsSubstring("was used already"));
}

TEST_CASE("setup: from the passphrase one can go back to the code") {
  TestServer server;
  const TemporaryDirectory first;
  Found(server, first.Path());
  const TemporaryDirectory second;
  Setup setup(second.Path(), {}, kCheap);
  CHECK_FALSE(setup.State().may_return);
  setup.Join(mandua::sync::InviteDevice(first.Path()));
  REQUIRE(Wait(setup).step == SetupStep::kUnlock);
  CHECK(setup.State().may_return);
  setup.Unlock("not this one");
  CHECK_THAT(Wait(setup).error, ContainsSubstring("not the passphrase") &&
                                    !ContainsSubstring("capital"));
  setup.Unlock("nor this one");
  CHECK_THAT(Wait(setup).error,
             ContainsSubstring("capital") && ContainsSubstring("recovery key"));

  setup.Return();
  CHECK(setup.State().step == SetupStep::kServer);
  CHECK(setup.State().error.empty());
  CHECK_FALSE(setup.State().may_return);
  setup.Join(mandua::sync::InviteDevice(first.Path()));
  REQUIRE(Wait(setup).step == SetupStep::kUnlock);
  setup.Unlock(kPassphrase);
  CHECK(Wait(setup).step == SetupStep::kDone);
  CHECK_FALSE(setup.State().may_return);
}

namespace {

// As version 0.1.0 left a folder.
void Age(const std::filesystem::path& root) {
  auto config = mandua::sync::LoadConfig(root).value();
  config.key.joining.clear();
  config.key.membership.clear();
  mandua::sync::SaveConfig(root, config);
}

// Puts a new server where a folder expects the one it knows.
void Replace(const std::filesystem::path& root, const TestServer& with) {
  auto config = mandua::sync::LoadConfig(root).value();
  config.server.url = with.Access().url;
  mandua::sync::SaveConfig(root, config);
}

}  // namespace

TEST_CASE("setup: the passphrase of before is not the only way on") {
  TestServer server;
  const TemporaryDirectory folder;
  Found(server, folder.Path());
  Age(folder.Path());
  TestServer anew;

  SECTION("the code is asked for if the server is another") {
    Replace(folder.Path(), anew);
    Setup setup(folder.Path(), {}, kCheap);
    REQUIRE(setup.State().step == SetupStep::kUnlock);
    setup.Unlock(kPassphrase);
    const auto other = Wait(setup);
    CHECK(other.step == SetupStep::kServer);
    CHECK_THAT(other.error, ContainsSubstring("new code"));
    setup.Join(anew.Code());
    CHECK(Wait(setup).step == SetupStep::kCreate);
  }
  SECTION("one can go to the code at once") {
    Setup setup(folder.Path(), {}, kCheap);
    CHECK(setup.State().may_return);
    setup.Return();
    CHECK(setup.State().step == SetupStep::kServer);
  }
  SECTION("a code is not taken for a passphrase") {
    Setup setup(folder.Path(), {}, kCheap);
    setup.Unlock(" " + anew.Code() + "\n");
    CHECK(Wait(setup).step == SetupStep::kCreate);
    setup.Create(kPassphrase, kPassphrase);
    CHECK(Wait(setup).step == SetupStep::kRecovery);
  }
}

TEST_CASE("setup: a device that its server does not know connects again") {
  TestServer server;
  const TemporaryDirectory folder;
  Found(server, folder.Path());
  CHECK_FALSE(mandua::sync::MustConnect(folder.Path()));
  TestServer anew;

  if (GENERATE(true, false)) {
    // It was forgotten.
    mandua::sql::Execute(
        OpenBeside(server.directory.Path() / "server.sqlite").get(),
        "DELETE FROM devices");
    CHECK_THROWS_AS(Synchronize(folder.Path()), mandua::sync::Refused);
  } else {
    // The server is another.
    Replace(folder.Path(), anew);
    CHECK_THROWS_AS(Synchronize(folder.Path()), mandua::sync::Stranger);
  }
  // So a phone takes the code of a computer too.
  CHECK(mandua::sync::MustConnect(folder.Path()));
  CHECK(mandua::sync::ComputerConnection(folder.Path()).State().step ==
        mandua::sync::ComputerStep::kCode);
  Setup setup(folder.Path(), {}, kCheap);
  CHECK(setup.State().step == SetupStep::kServer);
  CHECK(mandua::sync::TextOf(setup.State()).title ==
        "Connect this device again");

  setup.Join(anew.Code());
  REQUIRE(Wait(setup).step == SetupStep::kCreate);
  setup.Create(kPassphrase, kPassphrase);
  REQUIRE(Wait(setup).step == SetupStep::kRecovery);
  CHECK_FALSE(mandua::sync::MustConnect(folder.Path()));
}
