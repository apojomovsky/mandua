// Whatever comes from the network, from another device or from a file of
// somebody else is read here after being spoilt at random. It may be refused,
// and nothing else: `make memory-test` runs this too, with more of it, and
// finds what reads or writes where it should not.
// By another name, or this copy would take the place of that of the library,
// which has other options.
#define httplib httplib_of_the_test
// Left out on Windows for the same reason as in sync/http.cc.
#undef CPPHTTPLIB_USE_NON_BLOCKING_GETADDRINFO
#include <httplib.h>

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>

#include "mandua/copy.h"
#include "mandua/files.h"
#include "mandua/markdown.h"
#include "mandua/sync/connection.h"
#include "mandua/sync/http.h"
#include "mandua/sync/server_store.h"
#include "mandua/sync/vault.h"

#include "sync/changes.h"
#include "sync/crypto.h"
#include "sync/membership.h"
#include "sync/self.h"
#include "test_directory.h"

namespace {

namespace sync = mandua::sync;

// Another seed looks at other data. It is told if something fails.
unsigned Seed() {
  static const unsigned seed = [] {
    const char* chosen = std::getenv("MANDUA_SEED");
    return chosen != nullptr
               ? static_cast<unsigned>(std::strtoul(chosen, nullptr, 10))
               : std::random_device{}();
  }();
  return seed;
}

int Rounds(int usual) {
  const char* times = std::getenv("MANDUA_ROUNDS");
  return times != nullptr ? usual * std::max(1, std::atoi(times)) : usual;
}

class Spoiler {
 public:
  std::size_t Below(std::size_t end) { return random_() % end; }

  std::string Spoil(std::string text) {
    for (auto left = 1 + Below(8); left > 0; --left) {
      if (text.empty()) text = "x";
      const auto at = Below(text.size());
      const char any = static_cast<char>(Below(256));
      switch (Below(7)) {
        case 0:
          text[at] = any;
          break;
        case 1:
          // A bit, which keeps most letters being letters.
          text[at] = static_cast<char>(text[at] ^ (1 << Below(7)));
          break;
        case 2:
          text.insert(at, 1 + Below(4), any);
          break;
        case 3:
          text.erase(at, 1 + Below(16));
          break;
        case 4:
          text.resize(at);
          break;
        case 5:
          // Numbers and lengths, as large as they can be.
          text.insert(at, "99999999999999999999");
          break;
        default:
          text += text.substr(at);
      }
    }
    return text;
  }

 private:
  std::mt19937 random_{Seed()};
};

// Reads many spoilt ones. Only a proper refusal may come out of it.
void Try(int rounds, const std::vector<std::string>& good,
         const std::function<void(const std::string&)>& read) {
  Spoiler spoiler;
  for (int i = 0; i < rounds; ++i) {
    const auto text = spoiler.Spoil(good[spoiler.Below(good.size())]);
    try {
      read(text);
    } catch (const std::exception&) {
      // Refused.
    } catch (...) {
      FAIL("Something else, with seed " << Seed() << ", round " << i);
    }
  }
}

// The same, where one that was changed may never be taken.
void TryForged(int rounds, const std::string& good,
               const std::function<bool(const std::string&)>& taken) {
  Try(rounds, {good}, [&](const std::string& text) {
    if (text == good || !taken(text)) return;
    UNSCOPED_INFO("With seed " << Seed() << ": " << text);
    CHECK(text == good);
  });
}

}  // namespace

TEST_CASE("random data: codes, links, names and copies are only refused") {
  Try(Rounds(4000),
      {"mandua://192.0.2.5:8787/#" + std::string(114, 'A'),
       sync::ConnectionCode({"https://example.org:8787", sync::NewInvitation(),
                             false, std::string(32, 'b'),
                             std::string(16, 'c')}),
       sync::ConnectionCode(
           {"https://example.org:8787",
            sync::NewInvitation(),
            false,
            std::string(32, 'b'),
            {},
            {std::string(64, 'd'), {"https://relay.example.org/"}, true}})},
      [](const std::string& text) {
        static_cast<void>(sync::ParseConnectionCode(text));
      });
  Try(Rounds(4000), {"../assets/p.png", "a%20b.md", "C:/x", "n.md:s", "/a//b"},
      [](const std::string& text) {
        // Notes never lead out of their folder.
        const auto path = mandua::markdown::LinkedPath("a/b/c", text);
        if (path) CHECK(mandua::IsSafeRelativePath(*path));
      });
  TemporaryDirectory notes;
  std::ofstream(notes.Path() / "Plan.md") << "# Plan\n";
  std::filesystem::create_directory(notes.Path() / "work");
  std::ofstream(notes.Path() / "work" / "Other.md") << "Other\n";
  TemporaryDirectory work;
  const auto file = work.Path() / "copy.zip";
  static_cast<void>(mandua::SaveCopy(notes.Path(), file));
  std::ifstream input(file, std::ios::binary);
  const std::string copy((std::istreambuf_iterator<char>(input)), {});
  input.close();
  REQUIRE(!copy.empty());
  Try(Rounds(40), {copy}, [&](const std::string& text) {
    const TemporaryDirectory into;
    std::filesystem::create_directory(into.Path() / "notes");
    const auto spoilt = into.Path() / "spoilt.zip";
    std::ofstream(spoilt, std::ios::binary) << text;
    static_cast<void>(mandua::BringBackCopy(into.Path() / "notes", spoilt));
  });
}

TEST_CASE("random data: what is signed or sealed is never taken changed") {
  sync::Initialize();
  const auto joining = sync::JoiningKey(std::string(32, 'l'));
  const auto laptop = sync::FromSeed(std::string(32, 'a'));
  const auto phone = sync::FromSeed(std::string(32, 'b'));
  sync::VaultKey key;
  key.vault_id = std::string(32, '1');
  key.key = std::string(32, 'k');
  key.joining = joining.public_key;
  // Any public half will do.
  key.lock = sync::ReceiverFrom(std::string(32, 'l')).public_key;
  const auto membership = [&](const sync::Self& self) {
    return sync::MakeMembership(joining, key.vault_id, self,
                                std::string(64, 'c'));
  };
  const auto member = membership(laptop);
  REQUIRE(sync::ReadMembership(joining.public_key, key.vault_id, member));
  TryForged(Rounds(2000), member, [&](const std::string& text) {
    return sync::ReadMembership(joining.public_key, key.vault_id, text)
        .has_value();
  });

  key.membership = member;
  const auto change = sync::MakeChange(key, laptop, {member}, phone.id);
  REQUIRE(sync::ReadChange(key.vault_id, joining.public_key, change));
  TryForged(Rounds(1000), change, [&](const std::string& text) {
    static_cast<void>(sync::EarlierFacts(text));
    static_cast<void>(sync::KeyNumberOf(text));
    return sync::ReadChange(key.vault_id, joining.public_key, text)
               .has_value() ||
           sync::TellsRemoval(key, text, phone.id);
  });
  TryForged(Rounds(500), change, [&](const std::string& text) {
    static_cast<void>(sync::TakeChange(key, text, laptop));
    return true;
  });

  const auto sealed = sync::Seal(key, "id", "What nobody may change");
  TryForged(Rounds(4000), sealed, [&](const std::string& text) {
    static_cast<void>(sync::Unseal(key, "id", text));
    return true;
  });
}

TEST_CASE("random data: an always-on device goes on after bad requests") {
  const TemporaryDirectory directory;
  sync::ServerStore store(directory.Path() / "server.db");
  const std::string token(64, 'd');
  sync::HttpServer server(store, token);
  const int port = server.Bind("127.0.0.1", 0);
  std::thread serving([&] {
    server.Serve();
  });
  server.WaitUntilReady();
  const nlohmann::json vault = {{"id", std::string(32, '1')},
                                {"salt", std::string(32, '2')},
                                {"operations", 1},
                                {"memory", 8192},
                                {"passphrase", std::string(8, 'a')},
                                {"recovery", std::string(8, 'b')},
                                {"lock", std::string(64, 'c')},
                                {"joining", std::string(64, 'd')}};
  const nlohmann::json join = {{"membership", "m"}, {"credential", "c"}};
  const std::vector<std::string> bodies = {vault.dump(), join.dump(), "[1,2]"};
  const std::string id(64, 'e');
  const std::vector<std::string> paths = {
      "/v1/vault",   "/v1/vault/joining",  "/v1/keys?all=1",
      "/v1/devices", "/v1/objects/" + id,  "/v1/records/" + id,
      "/v1/objects", "/v1/changes?since=1"};
  httplib::Client client("127.0.0.1", port);
  client.set_tcp_nodelay(true);
  Spoiler spoiler;
  int sent = 0;
  int answered = 0;
  Try(Rounds(300), bodies, [&](const std::string& body) {
    auto path = paths[spoiler.Below(paths.size())];
    if (spoiler.Below(3) == 0) path = "/v1/" + spoiler.Spoil(path.substr(4));
    // What cannot be sent is not a matter of the server.
    path.erase(std::remove_if(path.begin(), path.end(),
                              [](char c) {
                                return c <= ' ' || c > '~';
                              }),
               path.end());
    const httplib::Headers headers = {
        {"Authorization",
         spoiler.Below(4) == 0 ? "Bearer x" : "Bearer " + token},
        {"If-Match", spoiler.Below(2) == 0 ? "0" : "99999999999999999999"}};
    // Not the one that waits for a change.
    if (path.find("since") != std::string::npos) return;
    const auto kind = spoiler.Below(3);
    const auto response =
        kind == 0   ? client.Get(path, headers)
        : kind == 1 ? client.Put(path, headers, body, "application/json")
                    : client.Post(path, headers, body, "application/json");
    ++sent;
    if (response) ++answered;
  });
  // Otherwise this would try nothing.
  CHECK(answered > sent * 9 / 10);
  const auto answer =
      client.Get("/v1/vault", {{"Authorization", "Bearer " + token}});
  CHECK(answer);
  if (answer) CHECK(answer->status < 500);
  server.Stop();
  serving.join();
}

TEST_CASE("random data: a device only refuses what a bad server answers") {
  httplib::Server server;
  std::string body;
  const auto say = [&](const httplib::Request&, httplib::Response& response) {
    response.set_header(
        "ETag", body.substr(0, 12).find_first_of("\r\n") == std::string::npos
                    ? "1"
                    : "x");
    response.set_content(body, "application/json");
  };
  server.Get(".*", say);
  server.set_tcp_nodelay(true);
  const int port = server.bind_to_any_port("127.0.0.1");
  std::thread serving([&] {
    server.listen_after_bind();
  });
  server.wait_until_ready();
  const auto remote = sync::Connect(
      {"http://127.0.0.1:" + std::to_string(port), std::string(64, 'd'), true});
  const std::vector<std::string> good = {
      R"({"id":"11","salt":"22","operations":1,"memory":8192,"passphrase":"aa",)"
      R"("recovery":"bb","lock":"cc","joining":"dd"})",
      R"([["aa",1],["bb",2]])", R"(["one","two"])"};
  Try(Rounds(300), good, [&](const std::string& text) {
    body = text;
    const auto ask = [](const auto& what) {
      try {
        static_cast<void>(what());
      } catch (const std::exception&) {
        // Refused.
      }
    };
    ask([&] {
      return remote->Vault();
    });
    ask([&] {
      return remote->Changes();
    });
    ask([&] {
      return remote->Members();
    });
    ask([&] {
      return remote->List();
    });
    ask([&] {
      return remote->ListRecords();
    });
    ask([&] {
      return remote->Get("aa");
    });
  });
  body = good[1];
  CHECK(remote->List().size() == 2);
  server.stop();
  serving.join();
}
