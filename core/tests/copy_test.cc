#include "mandua/copy.h"

#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "mandua/files.h"

#include "test_directory.h"

namespace fs = std::filesystem;
using mandua::BringBackCopy;
using mandua::PathFromUtf8;
using mandua::SaveCopy;
using mandua::WriteFileAtomically;

namespace {

std::string Bytes(const fs::path& file) {
  std::ifstream in(file, std::ios::binary);
  return {std::istreambuf_iterator<char>(in), {}};
}

struct Folders {
  TemporaryDirectory folder;
  fs::path notes = folder.Path() / "notes";
  fs::path other = folder.Path() / "other";
  fs::path copy = folder.Path() / "copy.zip";

  Folders() {
    fs::create_directories(notes);
    fs::create_directories(other);
  }
};

std::size_t CountFiles(const fs::path& root) {
  std::size_t count = 0;
  for (const auto& entry : fs::recursive_directory_iterator(root)) {
    if (entry.is_regular_file()) ++count;
  }
  return count;
}

}  // namespace

TEST_CASE("a copy brings back every note and file") {
  const Folders at;
  // More than a block, with every byte.
  std::string picture;
  for (int i = 0; i < 200000; ++i) picture += static_cast<char>(i % 251 - 100);
  WriteFileAtomically(at.notes / "a.md", "First\r\n");
  WriteFileAtomically(at.notes / "empty.md", "");
  WriteFileAtomically(at.notes / PathFromUtf8("casa/Ñandutí.md"), "tejido");
  WriteFileAtomically(at.notes / "assets/photo.png", picture);
  WriteFileAtomically(at.notes / ".mandua/settings", "theme=light");
  WriteFileAtomically(at.notes / ".hidden.md", "no");

  const auto copied = SaveCopy(at.notes, at.copy);
  CHECK(copied.notes == 3);
  CHECK(copied.others == 1);
  CHECK(CountFiles(at.folder.Path()) == 7);  // Nothing half written stays.

  const auto brought = BringBackCopy(at.other, at.copy);
  CHECK(brought.notes == 3);
  CHECK(brought.others == 1);
  CHECK(brought.beside == 0);
  CHECK(brought.same == 0);
  CHECK(Bytes(at.other / "a.md") == "First\r\n");
  CHECK(Bytes(at.other / PathFromUtf8("casa/Ñandutí.md")) == "tejido");
  CHECK(Bytes(at.other / "assets/photo.png") == picture);
  CHECK(fs::exists(at.other / "empty.md"));
  CHECK_FALSE(fs::exists(at.other / ".mandua"));
  CHECK(CountFiles(at.other) == 4);
}

TEST_CASE("bringing back a copy never replaces a note") {
  const Folders at;
  WriteFileAtomically(at.notes / "Same.md", "same");
  WriteFileAtomically(at.notes / "Plan.v2.md", "old");
  SaveCopy(at.notes, at.copy);
  WriteFileAtomically(at.notes / "Plan.v2.md", "new");

  auto brought = BringBackCopy(at.notes, at.copy);
  CHECK(brought.notes == 1);
  CHECK(brought.beside == 1);
  CHECK(brought.same == 1);
  CHECK(Bytes(at.notes / "Plan.v2.md") == "new");
  CHECK(Bytes(at.notes / "Plan.v2 copy.md") == "old");

  // Twice adds nothing.
  brought = BringBackCopy(at.notes, at.copy);
  CHECK(brought.notes == 0);
  CHECK(brought.same == 2);
  CHECK(CountFiles(at.notes) == 3);

  WriteFileAtomically(at.notes / "Plan.v2 copy.md", "third");
  brought = BringBackCopy(at.notes, at.copy);
  CHECK(Bytes(at.notes / "Plan.v2 copy.md") == "third");
  CHECK(Bytes(at.notes / "Plan.v2 copy 2.md") == "old");
}

TEST_CASE("a copy replaces an older one, and only if it can be made") {
  const Folders at;
  WriteFileAtomically(at.notes / "a.md", "one");
  WriteFileAtomically(at.copy, "older");
  CHECK_THROWS_AS(SaveCopy(at.notes, at.notes / "copy.zip"),
                  std::runtime_error);
  CHECK_THROWS_AS(SaveCopy(at.notes, at.folder.Path() / "gone/copy.zip"),
                  std::runtime_error);
  CHECK(Bytes(at.copy) == "older");
  CHECK(CountFiles(at.notes) == 1);
  SaveCopy(at.notes, at.copy);
  CHECK(BringBackCopy(at.other, at.copy).notes == 1);
  // Beside the notes, with a name that begins the same, is outside.
  const auto near = at.folder.Path() / "notes and more";
  fs::create_directory(near);
  CHECK_NOTHROW(SaveCopy(at.notes, near / "copy.zip"));
}

TEST_CASE("a damaged or foreign file changes nothing") {
  const Folders at;
  WriteFileAtomically(at.notes / "a.md", "the first note");
  WriteFileAtomically(at.notes / "b.md", "the second note");
  SaveCopy(at.notes, at.copy);
  const auto whole = Bytes(at.copy);
  const auto refused = [&](const std::string& bytes) {
    WriteFileAtomically(at.copy, bytes);
    CHECK_THROWS_AS(BringBackCopy(at.other, at.copy), std::runtime_error);
    CHECK(fs::is_empty(at.other));
  };
  refused("");
  refused("not a copy at all, but long enough to be one");
  for (std::size_t size = 0; size < whole.size(); size += 7) {
    refused(whole.substr(0, size));
  }
  auto changed = whole;
  changed[whole.find("second")] = 'S';
  refused(changed);

  // Places outside, which a name can have as long as another.
  for (const std::string name : {"../b", "/b.m", ".b.m"}) {
    auto moved = whole;
    for (auto found = moved.find("b.md"); found != std::string::npos;
         found = moved.find("b.md", found + 1)) {
      moved.replace(found, 4, name);
    }
    refused(moved);
  }
  CHECK_FALSE(fs::exists(at.folder.Path() / "b"));

  // Whatever byte is wrong, it ends well.
  for (std::size_t i = 0; i < whole.size(); ++i) {
    auto wrong = whole;
    wrong[i] = static_cast<char>(wrong[i] ^ 0x55);
    WriteFileAtomically(at.copy, wrong);
    try {
      BringBackCopy(at.other, at.copy);
    } catch (const std::runtime_error&) {
    }
  }
}

#ifndef _WIN32
TEST_CASE("a copy does not follow links out of the notes") {
  const Folders at;
  WriteFileAtomically(at.notes / "deep/a.md", "a");
  SaveCopy(at.notes, at.copy);
  const auto outside = at.folder.Path() / "outside";
  fs::create_directory(outside);
  fs::create_directory_symlink(outside, at.other / "deep");
  CHECK_THROWS_AS(BringBackCopy(at.other, at.copy), std::runtime_error);
  CHECK(fs::is_empty(outside));
  WriteFileAtomically(outside / "secret.md", "s");
  CHECK(SaveCopy(at.other, at.copy).notes == 0);
}

TEST_CASE("another program opens a copy") {
  const Folders at;
  WriteFileAtomically(at.notes / PathFromUtf8("casa/Ñandutí.md"), "tejido");
  SaveCopy(at.notes, at.copy);
  const auto run = [](const std::string& command) {
    // NOLINTNEXTLINE(cert-env33-c,concurrency-mt-unsafe)
    return std::system(command.c_str());
  };
  if (run("python3 -c 'import zipfile' 2>/dev/null") != 0) return;
  CHECK(run("python3 -m zipfile -t '" + at.copy.string() + "' >/dev/null") ==
        0);
  CHECK(run("python3 -m zipfile -e '" + at.copy.string() + "' '" +
            at.other.string() + "'") == 0);
  CHECK(Bytes(at.other / PathFromUtf8("casa/Ñandutí.md")) == "tejido");
}
#endif

TEST_CASE("a copy has a name with its date") {
  const TemporaryDirectory folder;
  const auto usual = mandua::CopyPathOf(folder.Path().string());
  CHECK(usual.parent_path() == folder.Path());
  CHECK(usual.filename().string().starts_with("Notes 2"));
  CHECK(usual.extension() == ".zip");
  CHECK(mandua::CopyPathOf("/x/mine") == fs::absolute("/x/mine.zip"));
  CHECK(mandua::CopyPathOf("/x/mine.zip") == fs::absolute("/x/mine.zip"));
}

TEST_CASE("what a copy brings back has the date of its last change") {
  const Folders at;
  constexpr std::int64_t march = 1772366400000;  // In 2026.
  WriteFileAtomically(at.notes / "a.md", "First\n", march);
  WriteFileAtomically(at.notes / "photo.png", "bytes", march);
  SaveCopy(at.notes, at.copy);
  BringBackCopy(at.other, at.copy);
  CHECK(mandua::ChangedAt(at.other / "a.md") == march);
  CHECK(mandua::ChangedAt(at.other / "photo.png") == march);
}
