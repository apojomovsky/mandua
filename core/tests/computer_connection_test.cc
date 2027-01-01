#include "mandua/sync/computer_connection.h"

#include <chrono>
#include <functional>
#include <string>
#include <thread>

#include <catch2/catch_test_macros.hpp>

#include "mandua/files.h"
#include "mandua/sync/home_server.h"
#include "mandua/sync/http.h"
#include "mandua/sync/joiner.h"
#include "mandua/sync/pairing.h"
#include "mandua/sync/phone_connection.h"
#include "mandua/sync/sync.h"

#include "test_directory.h"

namespace {

using namespace std::chrono_literals;
namespace sync = mandua::sync;
using Step = sync::ComputerStep;

constexpr const char* kPassphrase = "correct horse";

bool Becomes(const std::function<bool()>& so) {
  for (int i = 0; i < 750; ++i) {
    if (so()) return true;
    std::this_thread::sleep_for(20ms);
  }
  return false;
}

bool Reaches(const sync::ComputerConnection& phone, Step step) {
  return Becomes([&] {
    return phone.State().step == step;
  });
}

bool Reaches(const sync::PhoneConnection& computer, sync::PhoneStep step) {
  return Becomes([&] {
    const auto state = computer.State();
    return state.step == step && !state.busy;
  });
}

std::string Wrong(const std::string& number) {
  return number == "0000" ? "0001" : "0000";
}

void Synchronize(const std::filesystem::path& root) {
  const auto config = sync::LoadConfig(root).value();
  const auto remote = sync::Connect(config.server);
  sync::Synchronize(root, *remote, config.key);
}

}  // namespace

TEST_CASE("a phone connects to a computer, and both have all notes", "[sync]") {
  const auto here = sync::AddressHere();
  if (here.empty() || here.starts_with("127.")) SKIP("No network here");
  const TemporaryDirectory one;
  const TemporaryDirectory other;
  mandua::WriteFileAtomically(one.Path() / "Garden.md", "# Garden\n");
  mandua::WriteFileAtomically(other.Path() / "Ideas.md", "# Ideas\n");
  sync::PhoneConnection computer(one.Path(), {}, {1, 8U << 10U});
  computer.Create(kPassphrase);
  REQUIRE(Reaches(computer, sync::PhoneStep::kRecovery));
  computer.ConfirmSaved();
  REQUIRE(Reaches(computer, sync::PhoneStep::kCode));

  sync::ComputerConnection phone(other.Path(), {}, /*itself=*/true);
  CHECK(phone.State().step == Step::kCode);
  phone.Take("mandua://nothing");
  CHECK_FALSE(phone.State().error.empty());
  phone.Take(computer.State().link);
  CHECK(phone.State().step == Step::kConfirm);
  CHECK(phone.State().error.empty());
  CHECK(phone.State().address == here);
  // A link alone does nothing.
  std::this_thread::sleep_for(300ms);
  CHECK(computer.State().step == sync::PhoneStep::kCode);

  SECTION("with its number") {
    phone.Confirm("Pixel 9");
    CHECK(phone.State().step == Step::kSend);
    phone.Confirm("Pixel 9");
    REQUIRE(Reaches(phone, Step::kNumber));
    REQUIRE(Reaches(computer, sync::PhoneStep::kNumber));
    CHECK(computer.State().phone == "Pixel 9");
    CHECK_FALSE(sync::LoadConfig(other.Path()));
    computer.Enter(phone.State().number);
    REQUIRE(Reaches(phone, Step::kDone));
    CHECK(phone.State().configured);
    CHECK(phone.State().number.empty());
    REQUIRE(Reaches(computer, sync::PhoneStep::kDone));
    Synchronize(other.Path());
    Synchronize(one.Path());
    Synchronize(other.Path());
    for (const auto& root : {one.Path(), other.Path()}) {
      CHECK(std::filesystem::exists(root / "Garden.md"));
      CHECK(std::filesystem::exists(root / "Ideas.md"));
    }
    // Another link asks before anything else, and no changes nothing.
    const auto before = sync::LoadConfig(other.Path())->server.url;
    sync::ComputerConnection again(other.Path(), {}, /*itself=*/true);
    CHECK(again.State().step == Step::kCode);
    CHECK(again.State().configured);
    again.Take(sync::WritePairingCode(
        {here, 1, std::string(16, 'f'), std::string(5, 's')}));
    CHECK(again.State().step == Step::kTaken);
    again.Return();
    CHECK(again.State().step == Step::kCode);
    CHECK(again.State().configured);
    CHECK(sync::LoadConfig(other.Path())->server.url == before);

    // With a yes it goes on as the first time, to another computer.
    const TemporaryDirectory third;
    mandua::WriteFileAtomically(third.Path() / "Third.md", "# Third\n");
    sync::PhoneConnection another(third.Path(), {}, {1, 8U << 10U});
    another.Create(kPassphrase);
    REQUIRE(Reaches(another, sync::PhoneStep::kRecovery));
    another.ConfirmSaved();
    REQUIRE(Reaches(another, sync::PhoneStep::kCode));
    again.Take(another.State().link);
    REQUIRE(again.State().step == Step::kTaken);
    again.Confirm("Pixel 9");
    CHECK(again.State().step == Step::kConfirm);
    again.Confirm("Pixel 9");
    CHECK(again.State().step == Step::kSend);
    again.Confirm("Pixel 9");
    REQUIRE(Reaches(another, sync::PhoneStep::kNumber));
    another.Enter(again.State().number);
    REQUIRE(Reaches(again, Step::kDone));
    REQUIRE(Reaches(another, sync::PhoneStep::kDone));
    Synchronize(other.Path());
    Synchronize(third.Path());
    Synchronize(other.Path());
    for (const char* note : {"Garden.md", "Ideas.md", "Third.md"}) {
      CHECK(std::filesystem::exists(other.Path() / note));
      CHECK(std::filesystem::exists(third.Path() / note));
    }
  }

  SECTION("not with three mistakes") {
    phone.Confirm("Pixel 9");
    CHECK(phone.State().step == Step::kSend);
    phone.Confirm("Pixel 9");
    REQUIRE(Reaches(phone, Step::kNumber));
    REQUIRE(Reaches(computer, sync::PhoneStep::kNumber));
    const auto wrong = Wrong(phone.State().number);
    for (int i = 0; i < 3; ++i) {
      computer.Enter(wrong);
      REQUIRE(Becomes([&] {
        return !computer.State().busy;
      }));
    }
    REQUIRE(Reaches(phone, Step::kCode));
    CHECK_FALSE(phone.State().error.empty());
    CHECK_FALSE(phone.State().busy);
    CHECK_FALSE(sync::LoadConfig(other.Path()));
  }

  SECTION("not without agreeing that its notes go there") {
    phone.Confirm("Pixel 9");
    REQUIRE(phone.State().step == Step::kSend);
    CHECK_FALSE(phone.State().busy);
    // The computer does not know of it yet.
    std::this_thread::sleep_for(300ms);
    CHECK(computer.State().step == sync::PhoneStep::kCode);
    phone.Return();
    CHECK(phone.State().step == Step::kConfirm);
  }

  SECTION("not if it is not the computer") {
    phone.Return();
    CHECK(phone.State().step == Step::kCode);
    phone.Confirm("Pixel 9");
    CHECK(phone.State().step == Step::kCode);
  }
}

TEST_CASE("a computer that does not answer can be asked again", "[sync]") {
  const auto here = sync::AddressHere();
  if (here.empty() || here.starts_with("127.")) SKIP("No network here");
  const TemporaryDirectory folder;
  sync::PairingCode code{here, 1, std::string(16, 'f'), std::string(5, 's')};
  sync::ComputerConnection phone(folder.Path(), {}, /*itself=*/true);
  phone.Take(sync::WritePairingCode(code));
  phone.Confirm("Pixel 9");
  REQUIRE(Becomes([&] {
    return !phone.State().busy;
  }));
  CHECK(phone.State().step == Step::kConfirm);
  CHECK_FALSE(phone.State().error.empty());
}

TEST_CASE("a code that leads back to the phone is refused", "[sync]") {
  const TemporaryDirectory folder;
  sync::ComputerConnection phone(folder.Path());
  for (const std::string& address :
       {std::string("127.0.0.1"), std::string("127.1.2.3"),
        sync::AddressHere()}) {
    if (address.empty()) continue;
    const sync::PairingCode code{address, 4321, std::string(16, 'f'),
                                 std::string(5, 's')};
    phone.Take(sync::PairingLink(code));
    CHECK(phone.State().step == Step::kCode);
    CHECK_FALSE(phone.State().error.empty());
  }
}

TEST_CASE("a computer connects to another with the code typed", "[sync]") {
  const auto here = sync::AddressHere();
  if (here.empty() || here.starts_with("127.")) SKIP("No network here");
  const TemporaryDirectory one;
  const TemporaryDirectory other;
  mandua::WriteFileAtomically(one.Path() / "Garden.md", "# Garden\n");
  sync::PhoneConnection giver(one.Path(), {}, {1, 8U << 10U}, {},
                              /*anew=*/false, sync::Kind::kComputer);
  giver.Create(kPassphrase);
  REQUIRE(Reaches(giver, sync::PhoneStep::kRecovery));
  giver.ConfirmSaved();
  REQUIRE(Reaches(giver, sync::PhoneStep::kCode));
  CHECK(giver.State().typing);
  CHECK(TextOf(giver.State()).title == "Type this code on the other computer");
  const auto code = giver.State().code;
  CHECK(sync::IsShortCode(code));
  CHECK_FALSE(sync::IsShortCode(code.substr(1)));

  sync::ComputerConnection taker(other.Path(), {}, /*itself=*/false,
                                 sync::Kind::kComputer);
  taker.Take(code);
  REQUIRE(taker.State().step == Step::kConfirm);

  SECTION("without notes there is nothing to ask") {
    taker.Confirm("laptop");
  }
  SECTION("its notes are not sent without a yes") {
    mandua::WriteFileAtomically(other.Path() / "Ideas.md", "# Ideas\n");
    taker.Confirm("laptop");
    REQUIRE(taker.State().step == Step::kSend);
    CHECK(giver.State().step == sync::PhoneStep::kCode);
    taker.Confirm("laptop");
  }
  REQUIRE(Reaches(taker, Step::kNumber));
  REQUIRE(Reaches(giver, sync::PhoneStep::kNumber));
  CHECK(giver.State().phone == "laptop");
  const auto number = taker.State().number;
  giver.Enter(Wrong(number));
  REQUIRE(Becomes([&] {
    return !giver.State().error.empty();
  }));
  CHECK_FALSE(sync::LoadConfig(other.Path()));
  giver.Enter(number);
  REQUIRE(Reaches(taker, Step::kDone));
  REQUIRE(Reaches(giver, sync::PhoneStep::kDone));
  Synchronize(one.Path());
  Synchronize(other.Path());
  CHECK(std::filesystem::exists(other.Path() / "Garden.md"));
}
