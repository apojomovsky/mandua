#include "mandua/sync/connection.h"

#include <csignal>
#include <cstring>
#include <stdexcept>
#include <string>
#include <thread>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_exception.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include "mandua/files.h"
#include "mandua/sync/data_directory.h"
#include "mandua/sync/http.h"
#include "mandua/sync/server_store.h"
#include "mandua/sync/sync.h"
#include "mandua/sync/vault.h"

#include "known_server.h"
#include "test_directory.h"

namespace {

using Catch::Matchers::ContainsSubstring;
using Catch::Matchers::MessageMatches;
using mandua::sync::ConnectionCode;
using mandua::sync::HttpServer;
using mandua::sync::Identity;
using mandua::sync::ParseConnectionCode;
using mandua::sync::ServerAccess;
using mandua::sync::ServerStore;

// A server with its own certificate on a loopback port.
struct Server {
  Server(const TemporaryDirectory& directory, const Identity& identity,
         int wanted = 0)
      : store(directory.Path() / "server.sqlite"),
        http(store, identity),
        port(http.Bind("127.0.0.1", wanted)),
        thread([this] {
          http.Serve();
        }) {
    LetIn(directory.Path() / "server.sqlite",
          "0123456789abcdef0123456789abcdef");
    http.WaitUntilReady();
  }
  ~Server() {
    http.Stop();
    thread.join();
  }

  ServerStore store;
  HttpServer http;
  int port;
  std::thread thread;
};

// Presented by every device of these tests; each server lets it in.
constexpr const char* kInvitation = "0123456789abcdef0123456789abcdef";

ServerAccess Access(const Identity& identity, int port) {
  return {"https://127.0.0.1:" + std::to_string(port), kInvitation, false,
          mandua::sync::Fingerprint(identity)};
}

}  // namespace

TEST_CASE("a connection code holds all a device needs") {
  const auto identity = mandua::sync::NewIdentity();
  auto access = Access(identity, 8787);
  for (const char* address :
       {"https://192.0.2.50:8787", "https://notes.example.org",
        "https://[fd00::1]:8787", "https://host:1/below/this"}) {
    access.url = address;
    const auto code = ConnectionCode(access);
    CHECK(code.starts_with("mandua://" + std::string(address + 8) + "/#"));
    CHECK(code.size() == std::strlen(address) + 1 + 2 + 86);
    CHECK(mandua::sync::LooksLikeCode(code));
    const auto read = ParseConnectionCode(" " + code + "\n");
    CHECK(read.url == address);
    CHECK(read.token == kInvitation);
    CHECK(read.fingerprint == access.fingerprint);
    CHECK_FALSE(read.allow_http);
    CHECK(read.last_change.empty());
    access.last_change = mandua::sync::ChangeHash("a change");
    CHECK(ParseConnectionCode(ConnectionCode(access)).last_change ==
          access.last_change);
    access.last_change.clear();
  }

  CHECK(mandua::sync::NewInvitation() != mandua::sync::NewInvitation());
  CHECK(Fingerprint(mandua::sync::NewIdentity()) != access.fingerprint);
}

TEST_CASE("a connection code tells how to find it from other networks") {
  const auto identity = mandua::sync::NewIdentity();
  auto access = Access(identity, 8787);
  const auto before = ConnectionCode(access);
  access.away = {std::string(64, 'a'), {}, true};
  // Only at home: there is nothing more to tell.
  CHECK(ConnectionCode(access) == before);
  CHECK(ParseConnectionCode(before).away == mandua::sync::Away{});

  access.away.relays = {"https://relay.example.org/",
                        "https://other.example.org:444/"};
  const auto code = ConnectionCode(access);
  CHECK(code.find("relay.example.org") != std::string::npos);
  const auto read = ParseConnectionCode(code);
  CHECK(read.away == access.away);
  CHECK(read.fingerprint == access.fingerprint);
  CHECK(read.token == kInvitation);
  CHECK(read.url == access.url);
  for (std::size_t size = 0; size < code.size(); ++size) {
    CHECK_THROWS_AS(ParseConnectionCode(code.substr(0, size)),
                    std::invalid_argument);
  }
  const auto mark = code.find('#');
  CHECK_THROWS(ParseConnectionCode(code.substr(0, mark + 1) + "a b," +
                                   code.substr(mark + 1)));
}

TEST_CASE("only a whole connection code is accepted") {
  const auto identity = mandua::sync::NewIdentity();
  const auto code = ConnectionCode(Access(identity, 8787));
  for (std::size_t size = 0; size < code.size(); ++size) {
    CHECK_THROWS_AS(ParseConnectionCode(code.substr(0, size)),
                    std::invalid_argument);
    if (size > 0) {
      CHECK_THROWS_AS(ParseConnectionCode(code.substr(size)),
                      std::invalid_argument);
    }
  }
  CHECK_THROWS(ParseConnectionCode(code + "x"));
  CHECK_THROWS(ParseConnectionCode(code.substr(0, code.size() - 1) + "+"));
  CHECK_THROWS(ParseConnectionCode("mandua:///#" + code.substr(25)));
  CHECK_THROWS(ParseConnectionCode("mandua://a b/#" + code.substr(25)));
  CHECK_FALSE(mandua::sync::LooksLikeCode("https://host"));

  auto access = Access(identity, 8787);
  access.url = "http://host";
  CHECK_THROWS(ConnectionCode(access));
  access.url = "https://user@host";
  CHECK_THROWS(ConnectionCode(access));
  access = Access(identity, 8787);
  access.token = "chosen by a person";
  CHECK_THROWS(ConnectionCode(access));
  access = Access(identity, 8787);
  access.fingerprint.clear();
  CHECK_THROWS(ConnectionCode(access));
}

TEST_CASE("a server keeps its identity, also in a backup") {
  const TemporaryDirectory directory;
  const auto database = mandua::sync::ServerDatabase(directory.Path());
  const auto identity = ServerStore(database).GetIdentity();
  const auto again = ServerStore(database).GetIdentity();
  CHECK(Fingerprint(again) == Fingerprint(identity));

  const auto backup = mandua::sync::BackUp(directory.Path());
  const TemporaryDirectory other;
  mandua::sync::Restore(other.Path(), backup);
  const auto restored =
      ServerStore(mandua::sync::ServerDatabase(other.Path())).GetIdentity();
  CHECK(Fingerprint(restored) == Fingerprint(identity));
}

TEST_CASE("two devices join with the same code and synchronize") {
  const TemporaryDirectory storage;
  const auto identity = mandua::sync::NewIdentity();
  const Server server(storage, identity);
  const auto code = ConnectionCode(Access(identity, server.port));

  const TemporaryDirectory first;
  const TemporaryDirectory second;
  const auto remote = mandua::sync::Connect(ParseConnectionCode(code));
  const auto vault =
      mandua::sync::CreateVault(*remote, "correct horse", {1, 8U << 10U});
  mandua::WriteFileAtomically(first.Path() / "a.md", std::string(3000000, 'x'));
  mandua::sync::Synchronize(first.Path(), *remote, vault.key);

  const auto joined = mandua::sync::Connect(ParseConnectionCode(code));
  const auto key = mandua::sync::UnlockVault(*joined, "correct horse");
  mandua::sync::Synchronize(second.Path(), *joined, key);
  CHECK(std::filesystem::file_size(second.Path() / "a.md") == 3000000);
}

TEST_CASE("a server with another certificate never gets the token") {
  const TemporaryDirectory storage;
  const auto identity = mandua::sync::NewIdentity();
  const auto impostor = mandua::sync::NewIdentity();
  // Were the token sent, this server would accept it.
  const Server server(storage, impostor);

  const auto remote = mandua::sync::Connect(Access(identity, server.port));
  CHECK_THROWS_MATCHES(
      remote->Vault(), std::runtime_error,
      MessageMatches(ContainsSubstring("Another device answers")));
  // Not taken for being offline, which would be retried in silence.
  try {
    static_cast<void>(remote->Vault());
  } catch (const std::exception& error) {
    CHECK(dynamic_cast<const mandua::sync::Unreachable*>(&error) == nullptr);
  }
  CHECK(mandua::sync::Connect(Access(impostor, server.port))->List().empty());
}

TEST_CASE("no answer is told in our words, with the detail apart") {
  const TemporaryDirectory storage;
  const auto identity = mandua::sync::NewIdentity();
  int port = 0;
  {
    const Server server(storage, identity);
    port = server.port;
  }
  const auto remote = mandua::sync::Connect(Access(identity, port));
  try {
    static_cast<void>(remote->Vault());
    FAIL("a server that is not there was not reported");
  } catch (const mandua::sync::Unreachable& error) {
    CHECK(std::string(error.what()) == "Cannot reach your always-on device");
    CHECK_FALSE(error.Detail().empty());
  }
}

TEST_CASE("without a code, only certificates the system trusts are accepted") {
  const TemporaryDirectory storage;
  const auto identity = mandua::sync::NewIdentity();
  const Server server(storage, identity);
  auto access = Access(identity, server.port);
  access.fingerprint.clear();
  // It is not told as a device that is off.
  CHECK_THROWS_MATCHES(mandua::sync::Connect(access)->Vault(),
                       std::runtime_error,
                       MessageMatches(ContainsSubstring("is not trusted")));

  access = Access(identity, server.port);
  access.token = std::string(32, 'x');
  CHECK_THROWS_MATCHES(
      mandua::sync::Connect(access)->Vault(), std::runtime_error,
      MessageMatches(ContainsSubstring("does not know this one")));
}

#ifndef _WIN32
TEST_CASE("a connection closed by the other side does not end the program") {
  const auto remote =
      mandua::sync::Connect({"https://127.0.0.1:1", "token", false, ""});
  CHECK(std::raise(SIGPIPE) == 0);
}
#endif
