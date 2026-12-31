// No edit is replaced by an older one, whatever the server returns.

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <random>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "mandua/files.h"
#include "mandua/sync/server_store.h"
#include "mandua/sync/sync.h"
#include "mandua/sync/vault.h"

#include "passing_remote.h"
#include "sync/crypto.h"
#include "test_directory.h"

namespace {

namespace fs = std::filesystem;
namespace sync = mandua::sync;

constexpr sync::KdfCost kCheap{1, 8U << 10U};

struct Folder {
  TemporaryDirectory directory;
  sync::VaultKey key;

  sync::Report Sync(sync::Remote& remote) const {
    return sync::Synchronize(directory.Path(), remote, key);
  }
  void Write(const std::string& path, const std::string& text) const {
    mandua::WriteFileAtomically(directory.Path() / path, text);
  }
  void Delete(const std::string& path) const {
    fs::remove(directory.Path() / path);
  }
  std::string Read(const std::string& path) const {
    std::ifstream input(directory.Path() / path, std::ios::binary);
    return {std::istreambuf_iterator<char>(input), {}};
  }
  // Every text in the folder, those in the trash too.
  std::string All() const {
    std::string all;
    for (const auto& entry :
         fs::recursive_directory_iterator(directory.Path())) {
      if (!entry.is_regular_file() ||
          entry.path().string().find("/.mandua/") != std::string::npos) {
        continue;
      }
      std::ifstream input(entry.path(), std::ios::binary);
      all.append(std::istreambuf_iterator<char>(input), {});
      all += '\n';
    }
    return all;
  }
  std::map<std::string, std::string> Files() const {
    std::map<std::string, std::string> files;
    for (const auto& entry : fs::directory_iterator(directory.Path())) {
      if (entry.is_regular_file()) {
        const auto name = entry.path().filename().string();
        files.emplace(name, Read(name));
      }
    }
    return files;
  }
};

// A server whose data can be copied and brought back.
struct Shelf {
  TemporaryDirectory directory;
  int count = 0;
  std::unique_ptr<sync::ServerStore> store;

  Shelf() { Open(); }
  fs::path File() const {
    return directory.Path() / (std::to_string(count) + ".sqlite");
  }
  void Open() { store = std::make_unique<sync::ServerStore>(File()); }
  fs::path Copy() {
    store.reset();
    const auto copy = directory.Path() / "copy";
    fs::copy_file(File(), copy, fs::copy_options::overwrite_existing);
    Open();
    return copy;
  }
  // As by hand, without telling the server.
  void BringBack(const fs::path& copy) {
    store.reset();
    ++count;
    fs::copy_file(copy, File());
    Open();
  }
};

// Calls the present revision of an object by another number.
class Same : public PassingRemote {
 public:
  Same(sync::Remote& remote, std::string id, std::int64_t revision)
      : PassingRemote(remote),
        id_(std::move(id)),
        real_(remote.Get(id_)->revision),
        told_(revision) {}

  std::vector<sync::RemoteObject> List() override {
    auto objects = remote_.List();
    for (auto& object : objects) {
      if (object.id == id_ && object.revision == real_) object.revision = told_;
    }
    return objects;
  }
  std::optional<sync::Blob> Get(std::string_view id) override {
    auto blob = remote_.Get(id);
    if (blob && id == id_ && blob->revision == real_) blob->revision = told_;
    return blob;
  }
  std::optional<std::int64_t> Put(std::string_view id, std::int64_t base,
                                  std::string_view data) override {
    return remote_.Put(id, id == id_ && base == told_ ? real_ : base, data);
  }

 private:
  const std::string id_;
  const std::int64_t real_;
  const std::int64_t told_;
};

struct Two {
  Shelf shelf;
  Folder a, b;
  Two() {
    a.key = sync::CreateVault(*shelf.store, "correct horse", kCheap).key;
    b.key = a.key;
  }
  std::string Id(const std::string& path) const {
    return sync::ObjectId(a.key, path);
  }
  void Share(const std::string& path, const std::string& text) {
    a.Write(path, text);
    a.Sync(*shelf.store);
    b.Sync(*shelf.store);
  }
  // The server gives an old version as the newest one.
  void Replay(const std::string& path, const std::string& data) {
    const auto now = shelf.store->Get(Id(path)).value();
    REQUIRE(shelf.store->Put(Id(path), now.revision, data));
  }
};

#ifndef _WIN32  // It does not let an open folder be moved.
// The disk goes as soon as the server is asked for its files.
class Unplugged : public PassingRemote {
 public:
  Unplugged(sync::Remote& remote, fs::path from, fs::path to)
      : PassingRemote(remote), from_(std::move(from)), to_(std::move(to)) {}
  std::vector<sync::RemoteObject> List() override {
    fs::rename(from_, to_);
    fs::create_directory(from_);
    return PassingRemote::List();
  }

 private:
  fs::path from_;
  fs::path to_;
};

TEST_CASE("a disk that goes while synchronizing deletes nothing") {
  Two two;
  two.a.Write("a.md", "mine");
  two.a.Sync(*two.shelf.store);
  const auto notes = two.a.directory.Path();
  const TemporaryDirectory away;
  Unplugged unplugged(*two.shelf.store, notes, away.Path() / "disk");
  CHECK_THROWS(two.a.Sync(unplugged));
  CHECK(fs::is_empty(notes));
  two.b.Sync(*two.shelf.store);
  CHECK(two.b.Read("a.md") == "mine");
}
#endif

}  // namespace

TEST_CASE("an old version that comes back does not replace what is newer") {
  Two two;
  two.Share("note.md", "old\n");
  const auto old = two.shelf.store->Get(two.Id("note.md")).value().data;
  two.Share("note.md", "new\n");
  two.Replay("note.md", old);
  two.b.Sync(*two.shelf.store);
  CHECK(two.b.Read("note.md") == "new\n");
  // It is sent again, for whoever comes next.
  Folder c;
  c.key = two.a.key;
  c.Sync(*two.shelf.store);
  CHECK(c.Read("note.md") == "new\n");
}

TEST_CASE("an old deletion that comes back deletes nothing") {
  Two two;
  two.Share("other.md", "stays\n");
  two.Share("note.md", "first\n");
  two.a.Delete("note.md");
  two.a.Sync(*two.shelf.store);
  const auto deletion = two.shelf.store->Get(two.Id("note.md")).value().data;
  two.b.Sync(*two.shelf.store);
  two.Share("note.md", "again\n");
  two.Replay("note.md", deletion);
  CHECK(two.b.Sync(*two.shelf.store).trashed.empty());
  CHECK(two.b.Read("note.md") == "again\n");
}

TEST_CASE(
    "after a restore, a device that was behind does not undo the others") {
  Two two;
  two.Share("note.md", "one\n");
  const auto copy = two.shelf.Copy();
  two.a.Write("note.md", "one\nwritten by a\n");
  two.a.Sync(*two.shelf.store);
  two.shelf.BringBack(copy);
  // It never saw what a wrote, and edits the same note, twice.
  two.b.Write("note.md", "one\nwritten by b\n");
  two.b.Sync(*two.shelf.store);
  two.b.Write("note.md", "one\nwritten by b, twice\n");
  two.b.Sync(*two.shelf.store);
  for (int i = 0; i < 2; ++i) {
    two.a.Sync(*two.shelf.store);
    two.b.Sync(*two.shelf.store);
  }
  for (const auto* each : {&two.a, &two.b}) {
    const auto all = each->All();
    CHECK(all.find("written by a") != std::string::npos);
    CHECK(all.find("written by b, twice") != std::string::npos);
  }
  CHECK(two.a.Files() == two.b.Files());
}

TEST_CASE("the same revision with another content is noticed before writing") {
  Two two;
  two.Share("note.md", "one\n");
  const auto copy = two.shelf.Copy();
  two.a.Write("note.md", "from a\n");
  two.a.Sync(*two.shelf.store);
  const auto revision = two.shelf.store->Get(two.Id("note.md"))->revision;
  two.shelf.BringBack(copy);
  two.b.Write("note.md", "from b\n");
  two.b.Sync(*two.shelf.store);
  // The server itself never does it, but another one could.
  Same same(*two.shelf.store, two.Id("note.md"), revision);
  two.a.Write("note.md", "from a, more\n");
  two.a.Sync(same);
  two.b.Sync(*two.shelf.store);
  CHECK(two.b.All().find("from b") != std::string::npos);
  CHECK(two.b.All().find("from a, more") != std::string::npos);
}

TEST_CASE("whatever happens, no text is lost and all devices end the same") {
  for (unsigned seed = 1; seed <= 60; ++seed) {
    CAPTURE(seed);
    std::mt19937 random(seed);
    const auto pick = [&random](unsigned count) {
      return random() % count;
    };
    Shelf shelf;
    std::vector<Folder> folders(3);
    folders[0].key =
        sync::CreateVault(*shelf.store, "correct horse", kCheap).key;
    for (auto& folder : folders) folder.key = folders[0].key;
    // Each edit replaces the text, and says which ones its writer replaced.
    std::set<std::string> replaced;
    std::set<std::string> written;
    std::vector<std::pair<std::string, std::string>> seen;
    std::optional<fs::path> copy;
    int number = 0;
    for (int step = 0; step < 40; ++step) {
      auto& folder = folders[pick(3)];
      const std::string path = pick(2) == 0 ? "a.md" : "b.txt";
      switch (pick(9)) {
        case 0:
        case 1:
        case 2: {
          if (const auto before = folder.Read(path); !before.empty()) {
            replaced.insert(before);
          }
          const auto text = "<" + std::to_string(++number) + ">";
          written.insert(text);
          folder.Write(path, text);
          break;
        }
        case 3:
          if (const auto before = folder.Read(path);
              !before.empty() && folder.Files().size() > 2) {
            replaced.insert(before);
            folder.Delete(path);
          }
          break;
        case 4:
          copy = shelf.Copy();
          break;
        case 5:
          if (copy && pick(2) == 0) shelf.BringBack(*copy);
          break;
        case 6: {
          const auto id = sync::ObjectId(folder.key, path);
          const auto now = shelf.store->Get(id);
          if (now) seen.emplace_back(id, now->data);
          if (seen.empty() || pick(2) == 0) break;
          const auto& [which, data] = seen[pick(seen.size())];
          const auto current = shelf.store->Get(which);
          shelf.store->Put(which, current ? current->revision : 0, data);
          break;
        }
        default:
          folder.Sync(*shelf.store);
      }
    }
    for (int round = 0; round < 4; ++round) {
      for (auto& folder : folders) folder.Sync(*shelf.store);
    }
    CHECK(folders[0].Files() == folders[1].Files());
    CHECK(folders[1].Files() == folders[2].Files());
    std::string all;
    for (const auto& folder : folders) all += folder.All();
    for (const auto& text : written) {
      if (replaced.contains(text)) continue;
      CAPTURE(text);
      CHECK(all.find(text) != std::string::npos);
    }
  }
}
