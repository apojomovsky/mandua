#include "mandua/attachments.h"

#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>

#include <catch2/catch_test_macros.hpp>

#include "mandua/edit_session.h"
#include "mandua/workspace.h"

#include "test_directory.h"

namespace {

std::string Bytes(const std::filesystem::path& path) {
  std::ifstream input(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(input), {}};
}

}  // namespace

TEST_CASE("attachments are stored once and never replaced") {
  const TemporaryDirectory directory;
  mandua::Workspace workspace(directory.Path());

  const auto first = workspace.Attach("work/plan", "My shot (1).PNG", "one");
  CHECK(first.path == "assets/My-shot--1-.PNG");
  CHECK(first.markdown == "![My-shot--1-](../assets/My-shot--1-.PNG)");
  CHECK(Bytes(directory.Path() / first.path) == "one");
  CHECK(workspace.Attach("work/plan", "My shot (1).PNG", "one").path ==
        first.path);
  CHECK(workspace.Attach("work/plan", "My shot (1).PNG", "two").path ==
        "assets/My-shot--1--2.PNG");
  CHECK(Bytes(directory.Path() / first.path) == "one");

  CHECK(workspace.Attach("top", "/etc/../.hidden", "x").markdown ==
        "[hidden](assets/hidden)");
  CHECK(workspace.Attach("top", "ñandutí.pdf", "x").path ==
        "assets/ñandutí.pdf");
  CHECK(workspace.Attach("top", "...", "x").path == "assets/file");
  const auto longest =
      workspace.Attach("top", std::string(300, 'a') + ".txt", "x").path;
  CHECK(longest.size() < 130);
  CHECK(longest.ends_with(".txt"));
  CHECK_THROWS_AS(
      workspace.Attach("top", "big",
                       std::string(mandua::kMaxAttachmentBytes + 1, 'x')),
      std::invalid_argument);
  CHECK_THROWS_AS(workspace.Attach("../outside", "a", "x"),
                  std::invalid_argument);
}

TEST_CASE("attachments never go through symbolic links") {
  const TemporaryDirectory directory;
  const TemporaryDirectory outside;
  mandua::Workspace workspace(directory.Path());
  std::filesystem::create_directory_symlink(outside.Path(),
                                            directory.Path() / "assets");

  CHECK_THROWS(workspace.Attach("note", "a.txt", "x"));
  CHECK(std::filesystem::is_empty(outside.Path()));
  std::ofstream(outside.Path() / "secret") << "secret";
  CHECK_FALSE(mandua::LinkedFile(directory.Path(), "note", "assets/secret")
                  .has_value());
}

TEST_CASE("linked files are found inside the notes only") {
  const TemporaryDirectory directory;
  mandua::Workspace workspace(directory.Path());
  workspace.Attach("a/note", "my file.txt", "x");
  std::filesystem::create_directory(directory.Path() / ".mandua");
  std::ofstream(directory.Path() / ".mandua" / "key") << "secret";

  CHECK(
      mandua::LinkedFile(directory.Path(), "a/note", "../assets/my-file.txt"));
  CHECK_FALSE(mandua::LinkedFile(directory.Path(), "note", "assets/missing"));
  CHECK_FALSE(mandua::LinkedFile(directory.Path(), "note", ".mandua/key"));
  CHECK_FALSE(mandua::LinkedFile(directory.Path(), "note", "../x"));
  CHECK_FALSE(mandua::LinkedFile(directory.Path(), "note", "assets"));
}

TEST_CASE("moving a note keeps its attachments linked") {
  const TemporaryDirectory directory;
  mandua::Workspace workspace(directory.Path());
  workspace.Create("note");
  const std::string text =
      "![a](assets/a.png) [b](assets/b) [c](other/assets/c)\n";
  workspace.Save("note", "# note\n\n", text);
  mandua::EditSession session(workspace);
  REQUIRE(session.Open("note"));

  session.Rename("x/y/note");
  CHECK(session.Contents() ==
        "![a](../../assets/a.png) [b](../../assets/b) [c](other/assets/c)\n");
  const auto saved = session.Save(session.Contents() + "more\n");
  REQUIRE(saved);
  CHECK_FALSE(saved->conflict);

  CHECK(workspace.Rename("x/y/note", "back") == "back");
  CHECK(workspace.Read("back") == text + "more\n");
}
