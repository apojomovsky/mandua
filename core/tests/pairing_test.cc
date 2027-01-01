#include "mandua/sync/pairing.h"

#include <cctype>
#include <chrono>
#include <fstream>
#include <memory>
#include <string>
#include <thread>

#include <catch2/catch_test_macros.hpp>

#include "mandua/sync/devices.h"

#include "crowd.h"
#include "sync/crypto.h"
#include "sync/membership.h"
#include "test_server.h"

namespace {

using namespace std::chrono_literals;
namespace sync = mandua::sync;
using State = sync::PairingHost::State;

constexpr const char* kPassphrase = "correct horse";

sync::PairingCode SomeCode() {
  return {"10.0.2.2", 40123, std::string(16, '\x8f'), "\x01\xff\x10zq"};
}

// Another number of four digits.
std::string Wrong(const std::string& number) {
  return number == "0000" ? "0001" : "0000";
}

std::string Nothing(const sync::PairingGuest&) {
  return "{}";
}

}  // namespace

TEST_CASE("a pairing code is read as it was written", "[sync]") {
  const auto code = SomeCode();
  const auto text = sync::WritePairingCode(code);
  CHECK(text.size() == 53);
  CHECK(sync::ReadPairingCode(text) == code);
  CHECK(sync::ReadPairingCode(sync::PairingLink(code)) == code);
  CHECK(sync::PairingLink(code).starts_with("https://"));
  std::string typed = " ";
  for (const char c : text) {
    if (c == '-') {
      typed += ' ';
    } else if (c == '0') {
      typed += 'o';
    } else if (c == '1') {
      typed += 'l';
    } else {
      typed += static_cast<char>(std::tolower(c));
    }
  }
  CHECK(sync::ReadPairingCode(typed) == code);
}

TEST_CASE("a pairing code with a mistake is refused", "[sync]") {
  const auto text = sync::WritePairingCode(SomeCode());
  CHECK_THROWS(sync::ReadPairingCode(""));
  CHECK_THROWS(sync::ReadPairingCode(text.substr(0, text.size() - 1)));
  CHECK_THROWS(sync::ReadPairingCode(text + "0"));
  CHECK_THROWS(sync::ReadPairingCode("mandua://example.org/#abc"));
  int passed = 0;
  for (std::size_t i = 0; i < text.size(); ++i) {
    if (text[i] == '-') continue;
    auto other = text;
    other[i] = other[i] == '7' ? '8' : '7';
    try {
      static_cast<void>(sync::ReadPairingCode(other));
      ++passed;
    } catch (const std::invalid_argument&) {
    }
  }
  // One byte tells all but one in 256.
  CHECK(passed <= 2);
}

TEST_CASE("a pairing code only leads to a local network", "[sync]") {
  // The networks of RFC 1918, those without a router, and this computer.
  const auto is_local = [](int first, int second) {
    return first == 10 || first == 127 ||
           (first == 172 && second >= 16 && second <= 31) ||
           (first == 192 && second == 168) || (first == 169 && second == 254);
  };
  auto code = SomeCode();
  int mistaken = 0;
  for (int first = 0; first < 256; ++first) {
    for (int second = 0; second < 256; ++second) {
      code.address =
          std::to_string(first) + '.' + std::to_string(second) + ".3.4";
      bool taken = true;
      try {
        taken = sync::ReadPairingCode(sync::WritePairingCode(code)) == code;
      } catch (const std::invalid_argument&) {
        taken = false;
      }
      if (taken != is_local(first, second)) ++mistaken;
    }
  }
  CHECK(mistaken == 0);
  for (const std::string bad : {"192.0.2.5", "example.org", "::1", ""}) {
    code.address = bad;
    CHECK_THROWS(sync::WritePairingCode(code));
  }
}

TEST_CASE("a device enters with a code and a number, without the passphrase",
          "[sync]") {
  TestServer server;
  const TemporaryDirectory computer;
  const TemporaryDirectory phone;
  server.Connect(computer.Path(), kPassphrase);

  CHECK_THROWS_AS(sync::Doorkeeper(computer.Path(), "another one"),
                  sync::WrongSecret);
  sync::Doorkeeper doorkeeper(computer.Path(), kPassphrase);
  sync::PairingHost host("127.0.0.1");
  CHECK(host.Now() == State::kExpired);
  const auto code = host.Offer(1min);
  CHECK(host.Now() == State::kWaiting);

  sync::PairingVisit visit(sync::ReadPairingCode(sync::WritePairingCode(code)));
  const auto number = visit.Ask("Pixel");
  CHECK(number.size() == 4);
  CHECK(host.Now() == State::kAsking);
  REQUIRE(host.Guest());
  CHECK(host.Guest()->name == "Pixel");

  std::unique_ptr<sync::Joiner> joiner;
  std::string failure;
  std::thread waiting([&] {
    try {
      joiner = visit.Enter(phone.Path());
    } catch (const std::exception& error) {
      failure = error.what();
    }
  });
  const auto admit = [&](const sync::PairingGuest& guest) {
    return doorkeeper.Admit(guest);
  };
  CHECK_FALSE(host.Enter(Wrong(number), admit));
  // What fails on the way can be tried again.
  CHECK_THROWS(host.Enter(number, [](const auto&) -> std::string {
    throw std::runtime_error("no network");
  }));
  CHECK(host.Now() == State::kAsking);
  CHECK(host.Enter(number, admit));
  waiting.join();
  CHECK(failure.empty());
  REQUIRE(joiner);
  CHECK(host.Now() == State::kDone);
  joiner->Save();

  // Both have the same notes.
  std::ofstream(computer.Path() / "From the computer.md") << "one\n";
  std::ofstream(phone.Path() / "From the phone.md") << "two\n";
  for (const auto* root : {&computer, &phone, &computer}) {
    const auto config = sync::LoadConfig(root->Path()).value();
    const auto remote = sync::Connect(config.server);
    sync::Synchronize(root->Path(), *remote, config.key);
  }
  CHECK(std::filesystem::exists(phone.Path() / "From the computer.md"));
  CHECK(std::filesystem::exists(computer.Path() / "From the phone.md"));
  CHECK(server.store.Members().size() == 2);
}

TEST_CASE("three wrong numbers cancel", "[sync]") {
  sync::PairingHost host("127.0.0.1");
  sync::PairingVisit visit(host.Offer(1min));
  const auto number = visit.Ask("Pixel");
  bool given = false;
  const auto admit = [&given](const sync::PairingGuest&) {
    given = true;
    return std::string("{}");
  };
  for (int i = 0; i < 3; ++i) CHECK_FALSE(host.Enter(Wrong(number), admit));
  CHECK(host.Now() == State::kCancelled);
  CHECK_FALSE(host.Enter(number, admit));
  CHECK_FALSE(given);
  const TemporaryDirectory phone;
  CHECK_THROWS(visit.Enter(phone.Path()));
  CHECK_FALSE(sync::LoadConfig(phone.Path()));
}

TEST_CASE("a pairing code serves once, and not for ever", "[sync]") {
  sync::PairingHost host("127.0.0.1");
  const auto code = host.Offer(1min);
  sync::PairingVisit thief(code);
  CHECK_FALSE(thief.Ask("Another").empty());
  // The phone of the user shows no number, so nobody types one.
  sync::PairingVisit late(code);
  CHECK_THROWS(late.Ask("Pixel"));

  // A new code leaves out who used the one before.
  const auto next = host.Offer(1min);
  CHECK_FALSE(host.Guest());
  const TemporaryDirectory folder;
  CHECK_THROWS(thief.Enter(folder.Path()));
  CHECK_THROWS(sync::PairingVisit(code).Ask("Pixel"));
  CHECK_FALSE(sync::PairingVisit(next).Ask("Pixel").empty());

  const auto old = host.Offer(0ms);
  CHECK(host.Now() == State::kExpired);
  CHECK_THROWS(sync::PairingVisit(old).Ask("Pixel"));
}

TEST_CASE("a device tells nothing to another computer", "[sync]") {
  sync::PairingHost host("127.0.0.1");
  auto code = host.Offer(1min);
  code.fingerprint[3] = static_cast<char>(code.fingerprint[3] ^ 1);
  CHECK_THROWS(sync::PairingVisit(code).Ask("Pixel"));
  CHECK(host.Now() == State::kWaiting);
}

TEST_CASE("without the number nobody gets anything", "[sync]") {
  sync::PairingHost host("127.0.0.1");
  const auto code = host.Offer(1min);
  sync::PairingVisit visit(code);
  const auto number = visit.Ask("Pixel");
  const TemporaryDirectory folder;
  // One that did not ask has no claim, before and after the other gets in.
  CHECK_THROWS(sync::PairingVisit(code).Enter(folder.Path()));
  CHECK(host.Enter(number, Nothing));
  CHECK_THROWS(sync::PairingVisit(code).Enter(folder.Path()));
  CHECK(host.Now() == State::kLetIn);
}

TEST_CASE("the name of a phone cannot change the text around it", "[sync]") {
  const auto shown = [](const std::string& name) {
    sync::PairingHost host("127.0.0.1");
    sync::PairingVisit visit(host.Offer(1min));
    static_cast<void>(visit.Ask(name));
    return host.Guest()->name;
  };
  // What turns text, ends a line, hides or begins an order of a terminal.
  CHECK(shown("\u202eAna\u2066\u2028\u200b\u009b\n\x1b") == "Ana");
  CHECK(shown("Teléfono de Ñandú 手机 \U0001f4f1") ==
        "Teléfono de Ñandú 手机 \U0001f4f1");
  std::string longest;
  for (int i = 0; i < 40; ++i) longest += "ñ";
  CHECK(shown(longest + "ñ") == longest);
}

TEST_CASE("giving up ends the wait for the number", "[sync]") {
  sync::PairingHost host("127.0.0.1");
  sync::PairingVisit visit(host.Offer(1min));
  static_cast<void>(visit.Ask("Pixel"));
  const TemporaryDirectory folder;
  std::thread cancels([&visit] {
    std::this_thread::sleep_for(100ms);
    visit.Cancel();
  });
  CHECK_THROWS(visit.Enter(folder.Path()));
  cancels.join();
}

#ifndef _WIN32
TEST_CASE("strangers neither fill a computer that connects a phone nor hold it",
          "[sync]") {
  auto host = std::make_unique<sync::PairingHost>("127.0.0.1");
  const auto code = host->Offer(1min);
  {
    const Crowd crowd(code.port, 200);
    std::this_thread::sleep_for(200ms);
    // Each one takes a file of the program, which may have 1024.
    CHECK(crowd.Open() < 50);
    // The phone gets its turn while they are still there.
    std::this_thread::sleep_for(3s);
    sync::PairingVisit visit(code);
    CHECK(visit.Ask("Pixel").size() == 4);
  }
  const Crowd crowd(code.port, 200);
  const auto before = std::chrono::steady_clock::now();
  host.reset();
  CHECK(std::chrono::steady_clock::now() - before < 2s);
}
#endif

TEST_CASE("a phone that enters after a device was removed reads what is new",
          "[sync]") {
  TestServer server;
  const TemporaryDirectory computer;
  const TemporaryDirectory lost;
  const TemporaryDirectory phone;
  const auto synchronize = [](const std::filesystem::path& root) {
    const auto config = sync::LoadConfig(root).value();
    sync::Synchronize(root, *sync::Connect(config.server), config.key);
  };
  server.Connect(computer.Path(), kPassphrase);
  server.Connect(lost.Path(), kPassphrase);
  synchronize(computer.Path());
  synchronize(lost.Path());

  sync::Doorkeeper doorkeeper(computer.Path(), kPassphrase);
  const auto config = sync::LoadConfig(computer.Path()).value();
  const auto remote = sync::Connect(config.server);
  const auto devices =
      sync::ListDevices(computer.Path(), *remote, config.key).value();
  REQUIRE(devices.size() == 2);
  sync::RemoveDevice(computer.Path(), *remote, config.key,
                     devices[devices[0].ours ? 1 : 0].id);
  std::ofstream(computer.Path() / "After.md") << "after\n";
  synchronize(computer.Path());

  sync::PairingHost host("127.0.0.1");
  sync::PairingVisit visit(host.Offer(1min));
  const auto number = visit.Ask("Pixel");
  REQUIRE(host.Enter(number, [&](const auto& guest) {
    return doorkeeper.Admit(guest);
  }));
  visit.Enter(phone.Path())->Save();
  CHECK_NOTHROW(synchronize(phone.Path()));
  CHECK(std::filesystem::exists(phone.Path() / "After.md"));
  CHECK_THROWS(synchronize(lost.Path()));
}
