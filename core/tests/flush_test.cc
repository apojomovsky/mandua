// Files reach the disk before they take the place of others.
#ifdef __linux__

#include <sys/syscall.h>
#include <unistd.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "mandua/copy.h"
#include "mandua/files.h"

#include "test_directory.h"

namespace fs = std::filesystem;

namespace {

std::string Contents(const fs::path& path) {
  std::ifstream input(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(input),
          std::istreambuf_iterator<char>()};
}

// What was on the disk each time that it was asked to finish.
struct Flushed {
  std::string file;
  std::string destination;
};

struct Watched {
  fs::path destination;
  std::vector<Flushed> flushed;
};

std::optional<Watched> watched;

}  // namespace

// Takes the place of that of the system in this program.
extern "C" int fsync(int file) {
  if (watched) {
    const auto path = fs::read_symlink("/proc/self/fd/" + std::to_string(file));
    watched->flushed.push_back(
        {Contents(path), Contents(watched->destination)});
  }
  return static_cast<int>(syscall(SYS_fsync, file));
}

TEST_CASE("a file is on the disk before it takes the place of another") {
  const TemporaryDirectory temporary;
  const auto note = temporary.Path() / "n.md";
  mandua::WriteFileAtomically(note, "old");
  watched = Watched{note, {}};
  mandua::WriteFileAtomically(note, "new");
  const auto flushed = std::exchange(watched, std::nullopt)->flushed;
  REQUIRE(flushed.size() == 1);
  CHECK(flushed[0].file == "new");
  CHECK(flushed[0].destination == "old");
  CHECK(Contents(note) == "new");
}

TEST_CASE("copies are on the disk before they have their name") {
  const TemporaryDirectory temporary;
  const auto notes = temporary.Path() / "notes";
  const auto copy = temporary.Path() / "copy.zip";
  mandua::WriteFileAtomically(notes / "n.md", "the note");
  watched = Watched{copy, {}};
  mandua::SaveCopy(notes, copy);
  auto flushed = std::exchange(watched, std::nullopt)->flushed;
  REQUIRE(flushed.size() == 1);
  CHECK(flushed[0].file == Contents(copy));
  CHECK(flushed[0].destination.empty());

  fs::remove(notes / "n.md");
  watched = Watched{notes / "n.md", {}};
  mandua::BringBackCopy(notes, copy);
  flushed = std::exchange(watched, std::nullopt)->flushed;
  REQUIRE(flushed.size() == 1);
  CHECK(flushed[0].file == "the note");
  CHECK(flushed[0].destination.empty());
}

#endif
