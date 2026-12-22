#include "mandua/sync/sync.h"

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <thread>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "mandua/files.h"
#include "mandua/sync/http.h"
#include "mandua/sync/server_store.h"

#include "test_directory.h"

namespace {

namespace fs = std::filesystem;
using mandua::sync::Report;
using Paths = std::vector<std::string>;

constexpr mandua::sync::KdfCost kCheap{1, 8U << 10U};
constexpr const char* kToken = "a-token-long-enough";

std::string Slurp(const fs::path& path) {
  std::ifstream input(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(input),
          std::istreambuf_iterator<char>()};
}

// A server on a loopback port.
struct Server {
  TemporaryDirectory directory;
  mandua::sync::ServerStore store{directory.Path() / "server.sqlite"};
  mandua::sync::HttpServer http{store, kToken};
  int port = http.Bind("127.0.0.1", 0);
  std::thread thread{[this] {
    http.Serve();
  }};

  Server() { http.WaitUntilReady(); }
  ~Server() {
    http.Stop();
    thread.join();
  }

  auto Connect(const std::string& token = kToken) const {
    return mandua::sync::ConnectHttp("http://127.0.0.1:" + std::to_string(port),
                                     token,
                                     /*allow_http=*/false);
  }
};

struct Device {
  TemporaryDirectory directory;
  const Server& server;
  mandua::sync::VaultKey key;

  Report Sync() const {
    const auto remote = server.Connect();
    return mandua::sync::Synchronize(directory.Path(), *remote, key);
  }
  fs::path File(const std::string& path) const {
    return directory.Path() / path;
  }
  void Write(const std::string& path, const std::string& bytes) const {
    mandua::WriteFileAtomically(File(path), bytes);
  }
  std::string Read(const std::string& path) const { return Slurp(File(path)); }
  bool Has(const std::string& path) const { return fs::exists(File(path)); }
  void Delete(const std::string& path) const { fs::remove(File(path)); }
};

// Two devices sharing a new vault.
struct Pair {
  Server server;
  Device a{{}, server, {}};
  Device b{{}, server, {}};
  std::string recovery;

  Pair() {
    const auto remote = server.Connect();
    const auto created =
        mandua::sync::CreateVault(*remote, "correct horse", kCheap);
    recovery = created.recovery_key;
    a.key = created.key;
    b.key = mandua::sync::UnlockVault(*remote, "correct horse");
  }

  void Share(const std::string& path, const std::string& bytes) {
    a.Write(path, bytes);
    a.Sync();
    b.Sync();
  }
};

}  // namespace

TEST_CASE("a vault opens with its passphrase or recovery key only") {
  Pair pair;
  const auto remote = pair.server.Connect();
  REQUIRE(mandua::sync::UnlockVault(*remote, pair.recovery).key ==
          pair.a.key.key);
  REQUIRE_THROWS(mandua::sync::UnlockVault(*remote, "wrong horse"));
  REQUIRE_THROWS(mandua::sync::CreateVault(*remote, "another one", kCheap));
}

TEST_CASE("sealed content cannot be altered or moved") {
  const mandua::sync::VaultKey key{"vault", std::string(32, 'k')};
  const auto id = mandua::sync::ObjectId(key, "a.md");
  auto sealed = mandua::sync::Seal(key, id, "secret");
  REQUIRE(mandua::sync::Unseal(key, id, sealed) == "secret");
  REQUIRE_THROWS(
      mandua::sync::Unseal(key, mandua::sync::ObjectId(key, "b.md"), sealed));
  sealed.back() = static_cast<char>(sealed.back() ^ 1);
  REQUIRE_THROWS(mandua::sync::Unseal(key, id, sealed));
}

TEST_CASE("the server refuses wrong tokens and clients unsafe addresses") {
  Server server;
  REQUIRE_THROWS(server.Connect("not-the-right-token")->List());
  REQUIRE_THROWS(mandua::sync::ConnectHttp("http://example.com", kToken,
                                           /*allow_http=*/false));
  REQUIRE_NOTHROW(mandua::sync::ConnectHttp("http://example.com", kToken,
                                            /*allow_http=*/true));
  REQUIRE_THROWS(mandua::sync::ConnectHttp("ftp://host", kToken, true));
  REQUIRE_THROWS(mandua::sync::HttpServer(server.store, "short"));
}

TEST_CASE("notes and attachments travel, hidden files do not") {
  Pair pair;
  pair.a.Write("projects/Road map.md", "# Plan\n");
  pair.a.Write("image.bin", std::string("\0\xff", 2));
  pair.a.Write(".trash/old.md", "old");
  pair.a.Write(".secret", "no");
  REQUIRE(pair.a.Sync().uploaded == Paths{"image.bin", "projects/Road map.md"});
  REQUIRE(pair.b.Sync().downloaded ==
          Paths{"image.bin", "projects/Road map.md"});
  REQUIRE(pair.b.Read("projects/Road map.md") == "# Plan\n");
  REQUIRE(pair.b.Read("image.bin") == std::string("\0\xff", 2));
  REQUIRE_FALSE(pair.b.Has(".trash/old.md"));
  REQUIRE_FALSE(pair.b.Has(".secret"));
  const Report again = pair.a.Sync();
  REQUIRE(again.uploaded.empty());
  REQUIRE(again.downloaded.empty());
}

TEST_CASE("nothing readable reaches the server") {
  Pair pair;
  pair.a.Write("diagnosis.md", "very private words");
  pair.a.Sync();
  std::string everything;
  for (const auto& entry :
       fs::directory_iterator(pair.server.directory.Path())) {
    everything += Slurp(entry.path());
  }
  REQUIRE(everything.find("diagnosis") == std::string::npos);
  REQUIRE(everything.find("private") == std::string::npos);
  REQUIRE(everything.find("correct horse") == std::string::npos);
  REQUIRE(everything.find(pair.a.key.key) == std::string::npos);
}

TEST_CASE("edits to different lines merge and both devices converge") {
  Pair pair;
  pair.Share("note.md", "one\ntwo\nthree\n");
  pair.a.Write("note.md", "ONE\ntwo\nthree\n");
  pair.b.Write("note.md", "one\ntwo\nTHREE\n");
  pair.a.Sync();
  REQUIRE(pair.b.Sync().merged == Paths{"note.md"});
  pair.a.Sync();
  REQUIRE(pair.a.Read("note.md") == "ONE\ntwo\nTHREE\n");
  REQUIRE(pair.b.Read("note.md") == "ONE\ntwo\nTHREE\n");
}

TEST_CASE("overlapping edits keep both versions") {
  Pair pair;
  pair.Share("note.md", "one\n");
  pair.a.Write("note.md", "from a\n");
  pair.b.Write("note.md", "from b\n");
  pair.a.Sync();
  REQUIRE(pair.b.Sync().conflicts == Paths{"note-conflict.md"});
  pair.a.Sync();
  for (const auto* device : {&pair.a, &pair.b}) {
    REQUIRE(device->Read("note.md") == "from a\n");
    REQUIRE(device->Read("note-conflict.md") == "from b\n");
  }
}

TEST_CASE("different files created under one name are both kept") {
  Pair pair;
  pair.a.Write("photo.png", "a");
  pair.b.Write("photo.png", "b");
  pair.a.Sync();
  REQUIRE(pair.b.Sync().conflicts == Paths{"photo-conflict.png"});
  REQUIRE(pair.b.Read("photo.png") == "a");
  REQUIRE(pair.b.Read("photo-conflict.png") == "b");
}

TEST_CASE("deletions travel to the trash, but changes win over them") {
  Pair pair;
  pair.Share("gone.md", "bye\n");
  pair.Share("kept-by-b.md", "v1\n");
  pair.Share("kept-by-a.md", "v1\n");
  pair.a.Delete("gone.md");
  pair.a.Delete("kept-by-b.md");
  pair.a.Write("kept-by-a.md", "v2\n");
  pair.b.Write("kept-by-b.md", "v2\n");
  pair.b.Delete("kept-by-a.md");
  pair.a.Sync();
  REQUIRE(pair.b.Sync().trashed == Paths{"gone.md"});
  pair.a.Sync();
  for (const auto* device : {&pair.a, &pair.b}) {
    REQUIRE_FALSE(device->Has("gone.md"));
    REQUIRE(device->Read("kept-by-a.md") == "v2\n");
    REQUIRE(device->Read("kept-by-b.md") == "v2\n");
  }
  REQUIRE(pair.b.Read(".trash/gone.md") == "bye\n");
  // A file created again after its deletion is uploaded.
  pair.a.Write("gone.md", "back\n");
  pair.a.Sync();
  pair.b.Sync();
  REQUIRE(pair.b.Read("gone.md") == "back\n");
}

TEST_CASE("an emptied directory does not delete everything") {
  Pair pair;
  pair.Share("one.md", "1");
  pair.Share("two.md", "2");
  pair.a.Delete("one.md");
  pair.a.Delete("two.md");
  REQUIRE_THROWS(pair.a.Sync());
  pair.b.Sync();
  REQUIRE(pair.b.Has("one.md"));
}

TEST_CASE("skipped files are never treated as deleted") {
  Pair pair;
  pair.Share("folder/note.md", "text");
  pair.Share("other.md", "text");
  const TemporaryDirectory elsewhere;
  fs::rename(pair.a.File("folder"), elsewhere.Path() / "folder");
  fs::create_directory_symlink(elsewhere.Path() / "folder",
                               pair.a.File("folder"));
  REQUIRE(pair.a.Sync().uploaded.empty());
  pair.b.Sync();
  REQUIRE(pair.b.Has("folder/note.md"));
}

TEST_CASE("another vault, altered content and unsafe paths are refused") {
  Pair pair;
  pair.Share("note.md", "text");

  auto wrong = pair.b.key;
  wrong.vault_id = "another";
  const auto remote = pair.server.Connect();
  REQUIRE_THROWS(
      mandua::sync::Synchronize(pair.b.directory.Path(), *remote, wrong));

  const auto id = mandua::sync::ObjectId(pair.a.key, "note.md");
  const auto current = pair.server.store.Get(id);
  REQUIRE(current);
  pair.server.store.Put(id, current->revision, "garbage");
  REQUIRE_THROWS(pair.b.Sync());
  REQUIRE(pair.b.Read("note.md") == "text");
}

TEST_CASE("a path leaving the notes directory is never written") {
  Pair pair;
  const std::string path = "../escape.md";
  const auto id = mandua::sync::ObjectId(pair.a.key, path);
  // Version 1, not deleted, a 4-byte length, the path and the content.
  std::string payload{'\1', '\0', '\0',
                      '\0', '\0', static_cast<char>(path.size())};
  payload += path + "x";
  pair.server.store.Put(id, 0, mandua::sync::Seal(pair.a.key, id, payload));
  REQUIRE_THROWS(pair.b.Sync());
  REQUIRE_FALSE(
      fs::exists(pair.b.directory.Path().parent_path() / "escape.md"));
}

TEST_CASE("a server restored from backup does not revert newer files") {
  Pair pair;
  pair.Share("note.md", "old\n");
  const auto id = mandua::sync::ObjectId(pair.a.key, "note.md");
  const auto backup = pair.server.store.Get(id);
  REQUIRE(backup);
  pair.a.Write("note.md", "new\n");
  pair.a.Sync();

  const TemporaryDirectory directory;
  mandua::sync::ServerStore restored(directory.Path() / "restored.sqlite");
  restored.CreateVault(*pair.server.store.Vault());
  restored.Put(id, 0, backup->data);
  mandua::sync::Synchronize(pair.a.directory.Path(), restored, pair.a.key);
  REQUIRE(pair.a.Read("note.md") == "new\n");
  REQUIRE(restored.Get(id)->data != backup->data);
}

TEST_CASE("a device remembers its setup privately") {
  const TemporaryDirectory directory;
  REQUIRE_FALSE(mandua::sync::LoadConfig(directory.Path()));
  mandua::sync::SaveConfig(directory.Path(),
                           {"https://host", "token", false, {"vault", "key"}});
  const auto loaded = mandua::sync::LoadConfig(directory.Path());
  REQUIRE(loaded);
  REQUIRE(loaded->url == "https://host");
  REQUIRE(loaded->key.key == "key");
  const auto permissions =
      fs::status(directory.Path() / ".mandua" / "sync.sqlite").permissions();
  REQUIRE((permissions & (fs::perms::group_all | fs::perms::others_all)) ==
          fs::perms::none);
}
