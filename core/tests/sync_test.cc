#include "mandua/sync/sync.h"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <thread>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators_adapters.hpp>
#include <catch2/matchers/catch_matchers_exception.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

using Catch::Matchers::ContainsSubstring;
using Catch::Matchers::MessageMatches;

#include "mandua/files.h"
#include "mandua/notes_folder.h"
#include "mandua/places.h"
#include "mandua/sync/http.h"
#include "mandua/sync/server_store.h"
#include "mandua/trash.h"
#include "mandua/workspace.h"

#include "known_server.h"
#include "sync/crypto.h"
#include "sync/membership.h"
#include "sync/state.h"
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
  mandua::sync::HttpServer http{store, "for-whoever-joins"};
  int port = http.Bind("127.0.0.1", 0);
  std::thread thread{[this] {
    http.Serve();
  }};

  Server() {
    LetIn(directory.Path() / "server.sqlite", kToken);
    http.WaitUntilReady();
  }
  ~Server() {
    http.Stop();
    thread.join();
  }

  auto Connect(const std::string& token = kToken) const {
    return mandua::sync::Connect(
        {"http://127.0.0.1:" + std::to_string(port), token});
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

TEST_CASE("a membership is written in one way only") {
  const auto joining = mandua::sync::JoiningKey(std::string(32, 'l'));
  const auto text = mandua::sync::MakeMembership(
      joining, "vault", mandua::sync::FromSeed(std::string(32, 'k')),
      std::string(32, 'c'));
  REQUIRE(mandua::sync::ReadMembership(joining.public_key, "vault", text));
  for (std::size_t i = 0; i < text.size(); ++i) {
    auto altered = text;
    altered[i] = static_cast<char>(altered[i] ^ 0x20);
    INFO(i);
    REQUIRE_FALSE(
        mandua::sync::ReadMembership(joining.public_key, "vault", altered));
  }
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
  REQUIRE_THROWS(mandua::sync::Connect({"http://example.com", kToken, false}));
  REQUIRE_NOTHROW(mandua::sync::Connect({"http://example.com", kToken, true}));
  REQUIRE_THROWS(mandua::sync::Connect({"ftp://host", kToken, true}));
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
  const auto trash = mandua::ListTrash(pair.b.File(""));
  REQUIRE(trash.size() == 1);
  CHECK(trash[0].path == "gone.md");
  CHECK(trash[0].elsewhere);
  REQUIRE(pair.b.Read(".trash/" + trash[0].id + "/files/gone.md") == "bye\n");
  // A file created again after its deletion is uploaded.
  pair.a.Write("gone.md", "back\n");
  pair.a.Sync();
  pair.b.Sync();
  REQUIRE(pair.b.Read("gone.md") == "back\n");
}

TEST_CASE("what another device deleted is restored here, for all") {
  Pair pair;
  pair.Share("a.md", "kept\n");
  pair.Share("assets/b.png", "picture");
  pair.Share("other.md", "stays\n");
  pair.a.Delete("a.md");
  pair.a.Delete("assets/b.png");
  pair.a.Sync();
  pair.b.Sync();
  for (const auto& thing : mandua::ListTrash(pair.b.File(""))) {
    CHECK(mandua::RestoreFromTrash(pair.b.File(""), thing.id));
  }
  pair.b.Sync();
  pair.a.Sync();
  CHECK(pair.a.Read("a.md") == "kept\n");
  CHECK(pair.a.Read("assets/b.png") == "picture");
}

TEST_CASE("a restored note comes back on every device") {
  Pair pair;
  pair.Share("a.md", "kept\n");
  pair.Share("other.md", "stays\n");
  mandua::Workspace workspace(pair.a.File(""));
  workspace.Trash("a");
  pair.a.Sync();
  pair.b.Sync();
  REQUIRE_FALSE(pair.b.Has("a.md"));
  // It was not trashed there by anybody.
  REQUIRE_FALSE(mandua::Workspace(pair.b.File("")).RestoreLast());
  REQUIRE(workspace.RestoreLast()->path == "a");
  pair.a.Sync();
  pair.b.Sync();
  REQUIRE(pair.b.Read("a.md") == "kept\n");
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
  REQUIRE_THROWS_MATCHES(
      mandua::sync::Synchronize(pair.b.directory.Path(), *remote, wrong),
      std::runtime_error,
      MessageMatches(ContainsSubstring("has other notes now")));

  const auto id = mandua::sync::ObjectId(pair.a.key, "note.md");
  const auto current = pair.server.store.Get(id);
  REQUIRE(current);
  // Also one that says it is of a key that nobody has.
  auto later = pair.a.key;
  later.later.push_back(std::string(32, 'l'));
  const auto garbage =
      GENERATE_COPY(std::string("garbage"), mandua::sync::Seal(later, id, "x"));
  const auto database =
      OpenBeside(pair.server.directory.Path() / "server.sqlite");
  const auto write = mandua::sql::Prepare(
      database.get(),
      "UPDATE objects SET data = ?, revision = revision + 1 WHERE id = ?");
  mandua::sql::BindBlob(database.get(), write.get(), 1, garbage);
  mandua::sql::Bind(database.get(), write.get(), 2, id);
  mandua::sql::Run(database.get(), write.get());

  // A device that never had it brings the others, and tells it.
  pair.a.Write("other.md", "other");
  const Device fresh{{}, pair.server, pair.a.key};
  const auto report = fresh.Sync();
  REQUIRE(report.pending.size() == 1);
  CHECK(report.pending[0].reason.find("damaged") != std::string::npos);

  // One that has it sends it again, and then everybody has it.
  pair.b.Sync();
  REQUIRE(pair.b.Read("note.md") == "text");
  CHECK(fresh.Sync().pending.empty());
  CHECK(fresh.Read("note.md") == "text");
  pair.a.Sync();
  CHECK(pair.a.Read("note.md") == "text");
}

TEST_CASE("what is left out is named with its reason, and the rest arrives") {
  Pair pair;
  std::filesystem::create_directory(pair.b.directory.Path() / "Trip.md");
  std::ofstream(pair.a.directory.Path() / "video.mp4") << "x";
  std::filesystem::resize_file(pair.a.directory.Path() / "video.mp4",
                               33U << 20U);
  pair.a.Write("Trip.md", "bus");
  pair.a.Write("other.md", "other");
  for (int i = 0; i < 2; ++i) {
    const auto sent = pair.a.Sync();
    REQUIRE(sent.pending.size() == 1);
    CHECK(sent.pending[0].path == "video.mp4");
    CHECK(sent.pending[0].reason.find("32 MB") != std::string::npos);
    CHECK_FALSE(sent.pending[0].passing);
    const auto received = pair.b.Sync();
    REQUIRE(received.pending.size() == 1);
    CHECK(received.pending[0].path == "Trip.md");
    CHECK(received.pending[0].reason.find("folder") != std::string::npos);
    CHECK(pair.b.Read("other.md") == "other");
  }
  std::filesystem::rename(pair.b.directory.Path() / "Trip.md",
                          pair.b.directory.Path() / "Trips");
  CHECK(pair.b.Sync().pending.empty());
  CHECK(pair.b.Read("Trip.md") == "bus");
}

TEST_CASE("changes that wait are counted") {
  Pair pair;
  pair.a.Write("one.md", "1");
  pair.a.Write("two.md", "2");
  const auto& root = pair.a.directory.Path();
  CHECK(mandua::sync::CountUnsent(root) == 2);
  pair.a.Sync();
  CHECK(mandua::sync::CountUnsent(root) == 0);
  pair.a.Write("one.md", "other");
  std::filesystem::remove(root / "two.md");
  pair.a.Write("three.md", "3");
  CHECK(mandua::sync::CountUnsent(root) == 3);
}

TEST_CASE("a damaged version never brings an old one back") {
  Pair pair;
  pair.Share("note.md", "old\n");
  pair.a.Write("note.md", "new\n");
  pair.a.Sync();
  const auto id = mandua::sync::ObjectId(pair.a.key, "note.md");
  pair.server.store.Put(id, pair.server.store.Get(id)->revision, "garbage");
  // Whoever has the old one comes first.
  pair.b.Sync();
  pair.a.Sync();
  pair.b.Sync();
  CHECK(pair.a.Read("note.md") == "new\n");
  CHECK(pair.b.Read("note.md") == "new\n");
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
  pair.a.Write("good.md", "good");
  pair.a.Sync();
  CHECK(pair.b.Sync().pending.size() == 1);
  CHECK(pair.b.Read("good.md") == "good");
  REQUIRE_FALSE(
      fs::exists(pair.b.directory.Path().parent_path() / "escape.md"));
}

TEST_CASE(
    "a name that Windows refuses is left out there, and stays elsewhere") {
  Pair pair;
  pair.Share("good.md", "good");
  const std::string path = "Meeting: Monday.md";
  const auto id = mandua::sync::ObjectId(pair.a.key, path);
  std::string payload{'\1', '\0', '\0',
                      '\0', '\0', static_cast<char>(path.size())};
  payload += path + "x";
  const auto sealed = mandua::sync::Seal(pair.a.key, id, payload);
  pair.server.store.Put(id, 0, sealed);
  pair.a.Write("good.md", "better");
  pair.a.Sync();
  for (int i = 0; i < 2; ++i) {
    const auto report = pair.b.Sync();
    CHECK(pair.b.Read("good.md") == "better");
#ifdef _WIN32
    REQUIRE(report.pending.size() == 1);
    CHECK(report.pending[0].path == path);
    CHECK_FALSE(pair.b.Has("Meeting"));
#else
    CHECK(report.pending.empty());
    CHECK(pair.b.Read(path) == "x");
#endif
    CHECK(pair.server.store.Get(id)->data == sealed);
  }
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

namespace {

const mandua::sync::DeviceConfig kConnection = {
    {"https://host", "the-token-of-the-server", true, "print"},
    {"vault", "the-key-to-all-the-notes"}};

std::vector<fs::path> Connections() {
  std::vector<fs::path> found;
  std::error_code ignored;
  for (const auto& entry : fs::directory_iterator(
           mandua::CurrentPlaces().state / "connections", ignored)) {
    found.push_back(entry.path());
  }
  return found;
}

// Whether any file in the folder has the text, as it is or in hexadecimal.
bool Holds(const fs::path& root, const std::string& text) {
  for (const auto& entry : fs::recursive_directory_iterator(root)) {
    if (!entry.is_regular_file()) continue;
    std::ifstream input(entry.path(), std::ios::binary);
    const std::string bytes{std::istreambuf_iterator<char>(input), {}};
    if (bytes.find(text) != std::string::npos ||
        bytes.find(mandua::sync::Hex(text)) != std::string::npos) {
      return true;
    }
  }
  return false;
}

// A folder as earlier versions left it.
void KeepAsBefore(const fs::path& root) {
  mandua::sync::State state(root);
  state.Set("url", kConnection.server.url);
  state.Set("token", kConnection.server.token);
  state.Set("allow_http", "1");
  state.Set("fingerprint", kConnection.server.fingerprint);
  state.Set("vault_id", kConnection.key.vault_id);
  state.Set("key", kConnection.key.key);
  state.Record("a.md", 7, "text", {});
}

}  // namespace

TEST_CASE("a device remembers its setup privately") {
  const TemporaryDirectory directory;
  REQUIRE_FALSE(mandua::sync::LoadConfig(directory.Path()));
  mandua::sync::SaveConfig(
      directory.Path(),
      {{"https://host", "token", false, "print"}, {"vault", "key"}});
  const auto loaded = mandua::sync::LoadConfig(directory.Path());
  REQUIRE(loaded);
  REQUIRE(loaded->server.url == "https://host");
  REQUIRE(loaded->server.fingerprint == "print");
  REQUIRE(loaded->key.key == "key");
  REQUIRE(IsPrivate(directory.Path() / ".mandua" / "sync.sqlite"));
  const auto secrets = Connections();
  REQUIRE(secrets.size() == 1);
  for (const auto& place : {secrets.front(), secrets.front().parent_path()}) {
    REQUIRE(IsPrivate(place));
  }
}

TEST_CASE("the folder has neither the token nor the key") {
  const TemporaryDirectory directory;
  const auto root = directory.Path() / "notes";
  mandua::sync::SaveConfig(root, kConnection);
  REQUIRE_FALSE(Holds(root, kConnection.server.token));
  REQUIRE_FALSE(Holds(root, kConnection.key.key));

  // It is found again after moving the folder.
  fs::rename(root, directory.Path() / "moved");
  const auto loaded = mandua::sync::LoadConfig(directory.Path() / "moved");
  REQUIRE(loaded);
  REQUIRE(loaded->server.token == kConnection.server.token);

  // Connecting again leaves nothing of the former.
  auto next = kConnection;
  next.server.token = "another";
  mandua::sync::SaveConfig(directory.Path() / "moved", next);
  REQUIRE(Connections().size() == 1);
  REQUIRE(mandua::sync::LoadConfig(directory.Path() / "moved")->server.token ==
          "another");
}

TEST_CASE("the secrets of an earlier version are moved out of the folder") {
  const TemporaryDirectory directory;
  const auto& root = directory.Path();
  KeepAsBefore(root);
  REQUIRE(Holds(root, kConnection.key.key));

  SECTION("once") {
    for (int time = 0; time < 2; ++time) {
      const auto loaded = mandua::sync::LoadConfig(root);
      REQUIRE(loaded);
      REQUIRE(loaded->server.url == kConnection.server.url);
      REQUIRE(loaded->server.allow_http);
      REQUIRE(loaded->server.fingerprint == kConnection.server.fingerprint);
      REQUIRE(loaded->key.key == kConnection.key.key);
    }
    REQUIRE(Connections().size() == 1);
  }
  SECTION("while another program has the record open") {
    const mandua::sync::State other(root);
    REQUIRE(mandua::sync::LoadConfig(root));
  }
  SECTION("by two programs at once") {
    std::vector<std::thread> programs;
    std::atomic<int> connected = 0;
    for (int i = 0; i < 4; ++i) {
      programs.emplace_back([&] {
        if (mandua::sync::LoadConfig(root)) ++connected;
      });
    }
    for (auto& program : programs) program.join();
    REQUIRE(connected == 4);
    REQUIRE(Connections().size() == 1);
    REQUIRE(mandua::sync::LoadConfig(root));
  }
  REQUIRE_FALSE(Holds(root, kConnection.server.token));
  REQUIRE_FALSE(Holds(root, kConnection.key.key));
  // What was synchronized is still known.
  REQUIRE(mandua::sync::State(root).Find("a.md")->revision == 7);
}

TEST_CASE("a folder never seems disconnected while its secrets are moved") {
  for (int time = 0; time < 25; ++time) {
    const TemporaryDirectory directory;
    KeepAsBefore(directory.Path());
    std::vector<std::thread> programs;
    std::atomic<int> connected = 0;
    for (int i = 0; i < 6; ++i) {
      programs.emplace_back([&] {
        if (mandua::sync::LoadConfig(directory.Path())) ++connected;
      });
    }
    for (auto& program : programs) program.join();
    REQUIRE(connected == 6);
  }
}

TEST_CASE("a container without a place for secrets moves none") {
  const TemporaryDirectory directory;
  KeepAsBefore(directory.Path());
  auto places = mandua::CurrentPlaces();
  places.keeps_state = false;
  mandua::SetPlaces(places);
  const auto loaded = mandua::sync::LoadConfig(directory.Path());
  std::string error;
  try {
    mandua::sync::SaveConfig(directory.Path(), kConnection);
  } catch (const std::exception& problem) {
    error = problem.what();
  }
  REQUIRE(loaded);
  REQUIRE(error.find("lasting place") != std::string::npos);
  REQUIRE(Connections().empty());
  REQUIRE(Holds(directory.Path(), kConnection.key.key));
}

TEST_CASE("a folder does not choose which secrets are used") {
  const TemporaryDirectory directory;
  const auto& root = directory.Path();
  mandua::sync::SaveConfig(root, kConnection);
  {
    mandua::sync::State state(root);
    SECTION("of other notes") {
      state.Set("vault_id", "others");
    }
    SECTION("outside of their place") {
      state.Set("connection", "../config");
    }
    SECTION("that are gone") {
      fs::remove(Connections().front());
    }
  }
  REQUIRE_FALSE(mandua::sync::LoadConfig(root));
}

namespace {

constexpr std::int64_t kMarch = 1772366400000;  // In 2026.
constexpr std::int64_t kMay = 1777636800000;

std::int64_t DateOf(const Device& device, const std::string& path) {
  return mandua::ChangedAt(device.File(path)).value();
}

void Date(const Device& device, const std::string& path, std::int64_t date) {
  mandua::SetChangedAt(device.File(path), date);
}

}  // namespace

TEST_CASE("a note has the date of its last change on every device") {
  Pair pair;
  pair.a.Write("a.md", "one\n");
  pair.a.Write("photo.png", "bytes");
  Date(pair.a, "a.md", kMarch);
  Date(pair.a, "photo.png", kMarch);
  pair.a.Sync();
  pair.b.Sync();
  CHECK(DateOf(pair.b, "a.md") == kMarch);
  CHECK(DateOf(pair.b, "photo.png") == kMarch);

  pair.b.Write("a.md", "two\n");
  Date(pair.b, "a.md", kMay);
  pair.b.Sync();
  pair.a.Sync();
  CHECK(pair.a.Read("a.md") == "two\n");
  CHECK(DateOf(pair.a, "a.md") == kMay);
  CHECK(pair.a.Sync().uploaded.empty());
  CHECK(pair.b.Sync().uploaded.empty());

  // Both versions of a conflict keep theirs.
  pair.a.Write("a.md", "ours\n");
  Date(pair.a, "a.md", kMay + 60000);
  pair.b.Write("a.md", "theirs\n");
  Date(pair.b, "a.md", kMay + 120000);
  pair.a.Sync();
  REQUIRE(pair.b.Sync().conflicts == Paths{"a-conflict.md"});
  CHECK(DateOf(pair.b, "a.md") == kMay + 60000);
  CHECK(DateOf(pair.b, "a-conflict.md") == kMay + 120000);
}

TEST_CASE("notes that were sent without a date get the first one, once") {
  Pair pair;
  // As version 0.1.0 sent it.
  std::string payload{'\1', '\0', '\0', '\0', '\0', '\4'};
  payload += "a.mdone\n";
  const auto remote = pair.server.Connect();
  const auto id = mandua::sync::ObjectId(pair.a.key, "a.md");
  REQUIRE(remote->Put(id, 0, mandua::sync::Seal(pair.a.key, id, payload)));
  pair.a.Sync();
  pair.b.Sync();
  // It is from March in one, and arrived in May in the other.
  Date(pair.a, "a.md", kMarch);
  Date(pair.b, "a.md", kMay);
  for (const auto* device : {&pair.a, &pair.b}) {
    mandua::sync::State(device->directory.Path()).Drop("dated");
  }
  SECTION("the first one is seen first") {
    pair.a.Sync();
    pair.b.Sync();
  }
  SECTION("the first one is seen last") {
    pair.b.Sync();
    pair.a.Sync();
    pair.b.Sync();
  }
  CHECK(DateOf(pair.a, "a.md") == kMarch);
  CHECK(DateOf(pair.b, "a.md") == kMarch);
  CHECK(pair.a.Read("a.md") == "one\n");
  // And then there is nothing more to say.
  for (const auto* device : {&pair.a, &pair.b, &pair.a, &pair.b}) {
    const auto report = device->Sync();
    CHECK(report.uploaded.empty());
    CHECK(report.downloaded.empty());
  }
}

TEST_CASE("a wrong date does not keep a note away") {
  const std::string date = GENERATE("", "x", "-5", "0", "99999999999999999999",
                                    "9000000000000000000", "4102444800000");
  Pair pair;
  const auto part = [](const std::string& text) {
    return std::string(3, '\0') + static_cast<char>(text.size()) + text;
  };
  const std::string payload = std::string{'\3', '\0'} + part("a.md") +
                              part("d:1\n") + part(date) + "one\n";
  const auto remote = pair.server.Connect();
  const auto id = mandua::sync::ObjectId(pair.a.key, "a.md");
  REQUIRE(remote->Put(id, 0, mandua::sync::Seal(pair.a.key, id, payload)));
  CHECK(pair.a.Sync().downloaded == Paths{"a.md"});
  CHECK(pair.a.Read("a.md") == "one\n");
  // It is the one on which it arrived.
  const auto now = std::chrono::duration_cast<std::chrono::milliseconds>(
                       std::chrono::system_clock::now().time_since_epoch())
                       .count();
  CHECK(DateOf(pair.a, "a.md") > now - 60000);
  CHECK(DateOf(pair.a, "a.md") <= now);
}
