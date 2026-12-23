#include "mandua/sync/data_directory.h"

#include <atomic>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>

#include <catch2/catch_test_macros.hpp>

#include "mandua/files.h"
#include "mandua/sync/server_store.h"
#include "mandua/sync/sync.h"

#include "sqlite.h"
#include "test_directory.h"

namespace {

namespace fs = std::filesystem;
using mandua::sync::BackUp;
using mandua::sync::DataLock;
using mandua::sync::MountProblem;
using mandua::sync::Restore;
using mandua::sync::ServerDatabase;
using mandua::sync::ServerStore;

constexpr const char* kRoot =
    "1 0 0:50 / / rw,relatime - overlay overlay rw\n"
    "2 1 0:51 / /proc rw - proc proc rw\n";

std::string Mount(const std::string& root, const std::string& type = "ext4") {
  return kRoot + ("3 1 252:1 " + root + " /data rw master:1 - " + type +
                  " /dev/sda1 rw\n");
}

std::string Content(const fs::path& database, const char* id) {
  const auto blob = ServerStore(database).Get(id);
  return blob ? blob->data : "";
}

bool IsPrivate(const fs::path& path) {
  return (fs::status(path).permissions() &
          (fs::perms::group_all | fs::perms::others_all)) == fs::perms::none;
}

}  // namespace

TEST_CASE("only a mounted directory is safe for the server's data") {
  REQUIRE(MountProblem(Mount("/home/user/mandua"), "/data").empty());
  REQUIRE(MountProblem(Mount("/"), "/data").empty());
  REQUIRE(MountProblem(Mount("/home/me/volumes/notes"), "/data").empty());

  REQUIRE_FALSE(MountProblem(kRoot, "/data").empty());
  REQUIRE_FALSE(MountProblem("", "/data").empty());
  REQUIRE_FALSE(MountProblem(Mount("/home/me"), "/database").empty());
  REQUIRE_FALSE(MountProblem(Mount("/", "tmpfs"), "/data").empty());
  for (const char* volume :
       {"/var/lib/docker/volumes/mandua/_data", "/volumes/0123abcd/_data",
        "/home/me/.local/share/docker/volumes/x/_data"}) {
    REQUIRE_FALSE(MountProblem(Mount(volume), "/data").empty());
  }
  // The last mount on a path is the one in effect.
  REQUIRE_FALSE(
      MountProblem(Mount("/home/me") + "4 3 0:60 / /data rw - tmpfs tmpfs rw\n",
                   "/data")
          .empty());
}

TEST_CASE("a data directory serves one server at a time") {
  const TemporaryDirectory directory;
  {
    const DataLock lock(directory.Path() / "new");
    REQUIRE_THROWS(DataLock(directory.Path() / "new"));
  }
  REQUIRE_NOTHROW(DataLock(directory.Path() / "new"));
}

TEST_CASE("a backup made during writes is complete and private") {
  const TemporaryDirectory directory;
  const auto database = ServerDatabase(directory.Path());
  ServerStore store(database);
  REQUIRE(IsPrivate(database));
  const std::string data(20000, 'x');
  for (int i = 0; i < 50; ++i) store.Put("old" + std::to_string(i), 0, data);

  std::atomic<bool> stop{false};
  std::atomic<int> written{0};
  std::thread writer([&] {
    while (!stop) store.Put("new" + std::to_string(written++), 0, data);
  });
  while (written < 3) std::this_thread::yield();
  fs::path copy;
  for (int i = 0; i < 5; ++i) copy = BackUp(directory.Path());
  stop = true;
  writer.join();

  REQUIRE(copy == directory.Path() / "backup.sqlite");
  REQUIRE(IsPrivate(copy));
  {
    const auto opened = mandua::sql::Open(copy);
    const auto check =
        mandua::sql::Prepare(opened.get(), "PRAGMA integrity_check");
    REQUIRE(mandua::sql::Step(opened.get(), check.get()));
    REQUIRE(mandua::sql::Column(check.get(), 0) == "ok");
  }
  REQUIRE(Content(copy, "old49") == data);
}

TEST_CASE("a backup needs a database") {
  const TemporaryDirectory directory;
  REQUIRE_THROWS(BackUp(directory.Path()));
  REQUIRE_THROWS(BackUp(directory.Path() / "missing"));
  REQUIRE(fs::is_empty(directory.Path()));
}

TEST_CASE("restoring keeps the replaced database") {
  const TemporaryDirectory directory;
  const auto database = ServerDatabase(directory.Path());
  std::int64_t newest = 0;
  {
    ServerStore store(database);
    store.Put("note", 0, "old");
    BackUp(directory.Path());
    newest = *store.Put("note", 1, "new");
  }
  const auto replaced =
      Restore(directory.Path(), directory.Path() / "backup.sqlite");
  REQUIRE(Content(database, "note") == "old");
  REQUIRE(IsPrivate(database));
  REQUIRE(Content(replaced, "note") == "new");
  REQUIRE(fs::exists(directory.Path() / "backup.sqlite"));

  // A device that saw the replaced revisions must notice new ones, each time.
  const auto first = *ServerStore(database).Put("note", 1, "third");
  REQUIRE(first > newest);
  Restore(directory.Path(), directory.Path() / "backup.sqlite");
  REQUIRE(*ServerStore(database).Put("note", 1, "fourth") > first);
}

TEST_CASE("changes not yet folded into the database survive being replaced") {
  const TemporaryDirectory directory;
  const auto database = ServerDatabase(directory.Path());
  const TemporaryDirectory crashed;
  {
    ServerStore store(database);
    store.Put("note", 0, "old");
    BackUp(directory.Path());
    store.Put("note", 1, "new");
    // As a power cut would leave them.
    fs::copy(directory.Path(), crashed.Path());
  }
  REQUIRE(fs::exists(crashed.Path() / "server.sqlite-wal"));
  const auto replaced =
      Restore(crashed.Path(), directory.Path() / "backup.sqlite");
  REQUIRE(Content(replaced, "note") == "new");
  REQUIRE(Content(ServerDatabase(crashed.Path()), "note") == "old");
}

TEST_CASE("only a sound backup is restored, and never under a server") {
  const TemporaryDirectory directory;
  const auto database = ServerDatabase(directory.Path());
  ServerStore(database).Put("note", 0, "current");
  const auto backup = BackUp(directory.Path());
  const auto file = directory.Path() / "other.sqlite";

  REQUIRE_THROWS(Restore(directory.Path(), directory.Path() / "missing"));
  mandua::WriteFileAtomically(file, "not a database, but long enough to try");
  REQUIRE_THROWS(Restore(directory.Path(), file));
  mandua::WriteFileAtomically(file, "");
  REQUIRE_THROWS(Restore(directory.Path(), file));
  mandua::sql::Execute(mandua::sql::Open(file).get(), "CREATE TABLE t(x)");
  REQUIRE_THROWS(Restore(directory.Path(), file));
  {
    const DataLock server(directory.Path());
    REQUIRE_THROWS(Restore(directory.Path(), backup));
  }
  REQUIRE(Content(database, "note") == "current");

  const TemporaryDirectory empty;
  REQUIRE(Restore(empty.Path(), backup).empty());
  REQUIRE(Content(ServerDatabase(empty.Path()), "note") == "current");
}
