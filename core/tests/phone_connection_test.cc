#include "mandua/sync/phone_connection.h"

#include <chrono>
#include <fstream>
#include <functional>
#include <iterator>
#include <string>
#include <thread>

#include <catch2/catch_test_macros.hpp>

#include "mandua/files.h"
#include "mandua/sync/home_server.h"
#include "mandua/sync/http.h"
#include "mandua/sync/pairing.h"
#include "mandua/sync/sync.h"

#include "test_directory.h"

namespace {

using namespace std::chrono_literals;
namespace sync = mandua::sync;
using Step = sync::PhoneStep;

constexpr const char* kPassphrase = "correct horse";
constexpr sync::KdfCost kCheap = {1, 8U << 10U};

bool HasNetwork() {
  const auto address = sync::AddressHere();
  return !address.empty() && !address.starts_with("127.");
}

// Waits until it is as it should, for some seconds.
sync::PhoneState Until(const sync::PhoneConnection& connection,
                       const std::function<bool(const sync::PhoneState&)>& so) {
  auto state = connection.State();
  for (int i = 0; i < 500 && (state.busy || !so(state)); ++i) {
    std::this_thread::sleep_for(20ms);
    state = connection.State();
  }
  CHECK_FALSE(state.busy);
  CHECK(so(state));
  return state;
}

sync::PhoneState At(const sync::PhoneConnection& connection, Step step) {
  return Until(connection, [step](const auto& state) {
    return state.step == step;
  });
}

bool Failed(const sync::PhoneState& state) {
  return !state.error.empty();
}

std::string Wrong(const std::string& number) {
  return number == "0000" ? "0001" : "0000";
}

}  // namespace

TEST_CASE("connecting the first phone begins with a passphrase", "[sync]") {
  if (!HasNetwork()) SKIP("There is no network here");
  const TemporaryDirectory computer;
  const TemporaryDirectory phone;
  {
    sync::PhoneConnection connection(computer.Path(), {}, kCheap);
    CHECK(connection.State().step == Step::kCreate);
    connection.Create(kPassphrase, "another");
    CHECK(Failed(connection.State()));
    connection.Create(kPassphrase, kPassphrase);
    CHECK_FALSE(connection.State().may_leave);
    const auto saved = At(connection, Step::kRecovery);
    CHECK_FALSE(saved.recovery_key.empty());
    CHECK_FALSE(saved.may_leave);
    CHECK(saved.configured);
    connection.ConfirmSaved();
    const auto offered = At(connection, Step::kCode);
    CHECK(offered.error.empty());
    CHECK(offered.recovery_key.empty());
    CHECK(offered.may_leave);
    CHECK(sync::ReadPairingCode(offered.link) ==
          sync::ReadPairingCode(offered.code));

    sync::PairingVisit visit(sync::ReadPairingCode(offered.link));
    const auto number = visit.Ask("Pixel");
    CHECK(At(connection, Step::kNumber).phone == "Pixel");
    connection.Enter(Wrong(number));
    CHECK(Until(connection, Failed).step == Step::kNumber);
    connection.Enter(number);
    visit.Enter(phone.Path())->Save();
    At(connection, Step::kDone);
  }
  CHECK(sync::LoadConfig(phone.Path())->key.vault_id ==
        sync::LoadConfig(computer.Path())->key.vault_id);

  // The next one asks for the same passphrase.
  sync::PhoneConnection again(computer.Path(), {}, kCheap);
  CHECK(again.State().step == Step::kUnlock);
  again.Unlock("another one");
  CHECK(Until(again, Failed).step == Step::kUnlock);
  again.Unlock(kPassphrase);
  CHECK_FALSE(At(again, Step::kCode).link.empty());
}

TEST_CASE("codes follow each other, and end", "[sync]") {
  if (!HasNetwork()) SKIP("There is no network here");
  const TemporaryDirectory computer;
  sync::PhoneConnection connection(computer.Path(), {}, kCheap, {300ms, 1s});
  connection.Create(kPassphrase, kPassphrase);
  At(connection, Step::kRecovery);
  connection.ConfirmSaved();
  const auto first = At(connection, Step::kCode).link;
  Until(connection, [&first](const auto& state) {
    return !state.link.empty() && state.link != first;
  });
  Until(connection, [](const auto& state) {
    return state.link.empty();
  });
  connection.Renew(/*typing=*/true);
  const auto typed = Until(connection, [](const auto& state) {
    return !state.link.empty();
  });
  CHECK(typed.typing);
  std::this_thread::sleep_for(500ms);
  CHECK(connection.State().code == typed.code);
}

TEST_CASE("three wrong numbers give a new code", "[sync]") {
  if (!HasNetwork()) SKIP("There is no network here");
  const TemporaryDirectory computer;
  sync::PhoneConnection connection(computer.Path(), {}, kCheap);
  connection.Create(kPassphrase, kPassphrase);
  At(connection, Step::kRecovery);
  connection.ConfirmSaved();
  const auto before = At(connection, Step::kCode).link;
  sync::PairingVisit visit(sync::ReadPairingCode(before));
  const auto number = visit.Ask("Pixel");
  At(connection, Step::kNumber);
  for (int i = 0; i < 3; ++i) {
    connection.Enter(Wrong(number));
    Until(connection, Failed);
  }
  const auto after = At(connection, Step::kCode);
  CHECK(Failed(after));
  CHECK_FALSE(after.link.empty());
  CHECK(after.link != before);
}

TEST_CASE("a phone that goes away once let in does not stop the others",
          "[sync]") {
  if (!HasNetwork()) SKIP("There is no network here");
  const TemporaryDirectory computer;
  sync::PhoneConnection connection(computer.Path(), {}, kCheap,
                                   {2min, 10min, 300ms});
  connection.Create(kPassphrase, kPassphrase);
  At(connection, Step::kRecovery);
  connection.ConfirmSaved();
  const auto before = At(connection, Step::kCode).link;
  sync::PairingVisit visit(sync::ReadPairingCode(before));
  const auto number = visit.Ask("Pixel");
  At(connection, Step::kNumber);
  connection.Enter(number);
  const auto after = At(connection, Step::kCode);
  CHECK(Failed(after));
  CHECK(after.link != before);
}

TEST_CASE("a computer begins again, with its notes", "[sync]") {
  if (!HasNetwork()) SKIP("No network here");
  const TemporaryDirectory folder;
  mandua::WriteFileAtomically(folder.Path() / "Garden.md", "# Garden\n");
  const auto connect = [&folder](const std::string& passphrase, bool anew) {
    sync::PhoneConnection connection(folder.Path(), {}, kCheap, {}, anew);
    CHECK(connection.State().step == Step::kCreate);
    connection.Create(passphrase, passphrase);
    CHECK_FALSE(At(connection, Step::kRecovery).recovery_key.empty());
    connection.ConfirmSaved();
    At(connection, Step::kCode);
    const auto config = sync::LoadConfig(folder.Path()).value();
    sync::Synchronize(folder.Path(), *sync::Connect(config.server), config.key);
    return config;
  };
  const auto before = connect(kPassphrase, /*anew=*/false);
  {
    // Nothing is another until there is a passphrase.
    const sync::PhoneConnection looked(folder.Path(), {}, kCheap, {}, true);
    CHECK(sync::LoadConfig(folder.Path())->server.url == before.server.url);
  }
  // Another passphrase, as the one of before may be forgotten.
  const auto after = connect("battery staple", /*anew=*/true);
  CHECK(after.key.vault_id != before.key.vault_id);
  CHECK(after.server.fingerprint != before.server.fingerprint);
  std::ifstream note(folder.Path() / "Garden.md");
  CHECK(std::string(std::istreambuf_iterator<char>(note), {}) == "# Garden\n");
}
