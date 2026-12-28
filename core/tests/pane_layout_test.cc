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
using mandua::GlideOrigin;
using mandua::NewPaneOrigin;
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

TEST_CASE("a new pane glides in from the pane it was split from") {
  // Split to the right: the new pane is the right half, its split line is its
  // left side, and its far end shows first as it slides from left to right.
  CHECK(NewPaneOrigin(500, 0, 500, 600, DropZone::kRight) ==
        GlideOrigin{500, 0, 0, 600, true});
  // The other sides are the same, turned around.
  CHECK(NewPaneOrigin(0, 0, 500, 600, DropZone::kLeft) ==
        GlideOrigin{500, 0, 0, 600, false});
  CHECK(NewPaneOrigin(0, 300, 1000, 300, DropZone::kBottom) ==
        GlideOrigin{0, 300, 1000, 0, true});
  CHECK(NewPaneOrigin(0, 0, 1000, 300, DropZone::kTop) ==
        GlideOrigin{0, 300, 1000, 0, false});
  CHECK(NewPaneOrigin(10, 20, 300, 200, DropZone::kCenter) ==
        GlideOrigin{10, 20, 300, 200, false});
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

TEST_CASE("the notes of all panes are listed in order") {
  mandua::PaneLayout split;
  split.kind = mandua::PaneLayout::Kind::kRows;
  split.parts = {Tabs({"a", "b"}, "a"), Tabs({"c"}, "c")};
  CHECK(mandua::OpenNotes(split) == std::vector<std::string>{"a", "b", "c"});
}
