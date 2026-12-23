#include "mandua/pane_layout.h"

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "test_directory.h"

namespace {

using mandua::DropZone;
using mandua::PaneLayout;
using mandua::Session;
using mandua::ZoneAt;

PaneLayout Tabs(std::vector<std::string> notes, std::string shown) {
  PaneLayout layout;
  layout.notes = std::move(notes);
  layout.shown = std::move(shown);
  return layout;
}

PaneLayout Split(PaneLayout::Kind kind, int share, PaneLayout first,
                 PaneLayout second) {
  PaneLayout layout;
  layout.kind = kind;
  layout.share = share;
  layout.parts = {std::move(first), std::move(second)};
  return layout;
}

std::string Contents(const std::filesystem::path& path) {
  std::ifstream input(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(input), {}};
}

void Write(const std::filesystem::path& root, const std::string& text) {
  std::filesystem::create_directories(root / ".mandua");
  std::ofstream(root / ".mandua/session", std::ios::binary) << text;
}

}  // namespace

TEST_CASE("a drop near a side of a pane splits it there") {
  CHECK(ZoneAt(500, 300, 1000, 600) == DropZone::kCenter);
  CHECK(ZoneAt(10, 300, 1000, 600) == DropZone::kLeft);
  CHECK(ZoneAt(720, 300, 1000, 600) == DropZone::kRight);
  CHECK(ZoneAt(500, 10, 1000, 600) == DropZone::kTop);
  CHECK(ZoneAt(500, 599, 1000, 600) == DropZone::kBottom);
  // In a corner the side that is relatively nearer wins.
  CHECK(ZoneAt(50, 120, 1000, 600) == DropZone::kLeft);
  CHECK(ZoneAt(200, 12, 1000, 600) == DropZone::kTop);
  CHECK(ZoneAt(0, 0, 0, 0) == DropZone::kCenter);
}

TEST_CASE("the open notes are remembered in order") {
  TemporaryDirectory directory;
  const auto root = directory.Path();
  CHECK(mandua::LoadSession(root) == Session{});
  const Session session{Tabs({"b", "work/Road map", "c"}, "b"), "b"};
  mandua::SaveSession(root, session);
  CHECK(mandua::LoadSession(root) == session);
  // Earlier versions read and wrote a single pane this way.
  CHECK(Contents(root / ".mandua/session") == "b\nwork/Road map\nc\nb\n");
}

TEST_CASE("nested panes are remembered") {
  TemporaryDirectory directory;
  const auto root = directory.Path();
  const Session session{
      Split(PaneLayout::Kind::kColumns, 300, Tabs({"a", "b"}, "a"),
            Split(PaneLayout::Kind::kRows, 650, Tabs({"c"}, "c"),
                  Tabs({"x/d", "e"}, "e"))),
      "c"};
  mandua::SaveSession(root, session);
  CHECK(mandua::LoadSession(root) == session);
}

TEST_CASE("a damaged arrangement keeps its notes in one pane") {
  TemporaryDirectory directory;
  const auto root = directory.Path();
  const Session flat{Tabs({"a", "b"}, "b"), "b"};
  for (const char* text : {
           ".columns 500\n.tabs\na\na\nb\n",
           ".columns\n.tabs\na\na\n.tabs\nb\nb\n.focused b\n",
           ".columns 12x\n.tabs\na\n.tabs\nb\n",
           ".tabs\na\na\n.tabs\nb\nb\n",
           ".unknown\na\nb\n",
           "a\n.rows 500\nb\n",
       }) {
    Write(root, text);
    CAPTURE(text);
    CHECK(mandua::LoadSession(root) == flat);
  }
  std::string deep;
  for (int i = 0; i < 100000; ++i) deep += ".rows 500\n";
  Write(root, deep + "a\nb\n");
  CHECK(mandua::LoadSession(root) == flat);
}

TEST_CASE("sizes and focus outside the arrangement are corrected") {
  TemporaryDirectory directory;
  const auto root = directory.Path();
  Write(root, ".rows 5\n.tabs\na\n.tabs\nb\nb\n.focused gone\n");
  const auto session = mandua::LoadSession(root);
  CHECK(session.layout.share == 50);
  CHECK(session.layout.parts.at(0).shown == "a");
  CHECK(session.focused == "a");
}

TEST_CASE("an interface without panes keeps the arrangement") {
  using mandua::WithNotes;
  mandua::PaneLayout split;
  split.kind = mandua::PaneLayout::Kind::kRows;
  split.parts = {Tabs({"a", "b"}, "a"), Tabs({"c"}, "c")};
  const Session before{split, "c"};
  CHECK(mandua::OpenNotes(split) == std::vector<std::string>{"a", "b", "c"});
  CHECK(WithNotes(before, {"a", "b", "c"}, "c") == before);

  auto after = WithNotes(before, {"a", "b", "c", "d"}, "b");
  CHECK(after.layout.parts.at(0) == Tabs({"a", "b"}, "b"));
  CHECK(after.layout.parts.at(1) == Tabs({"c", "d"}, "c"));
  CHECK(after.focused == "b");
  // A pane without notes gives its space away.
  CHECK(WithNotes(before, {"b", "d"}, "d") ==
        Session{Tabs({"b", "d"}, "d"), "d"});
  CHECK(WithNotes(before, {}, "") == Session{});
  CHECK(WithNotes({}, {"x"}, "x") == Session{Tabs({"x"}, "x"), "x"});
}
