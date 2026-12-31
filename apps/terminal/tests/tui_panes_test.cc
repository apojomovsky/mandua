#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>

#include <catch2/catch_test_macros.hpp>
#include <ftxui/component/event.hpp>
#include <ftxui/component/mouse.hpp>
#include <ftxui/screen/screen.hpp>

#include "mandua/places.h"

#include "bench.h"
#include "terminal/colours.h"
#include "terminal/tui.h"
#include "test_directory.h"

namespace mandua::testing {

TEST_CASE("splits: keys split, move between panes and close them") {
  Bench bench("note\n");
  bench.Press(kSplit);
  CHECK(Says(bench, "Open another"));
  OpenThree(bench);
  bench.Press(kSplit);
  CHECK(bench.Screen()[0] == "beta         │gamma");
  CHECK(Tabs(bench) == "  n  b × │  c ×");
  // Typing goes to the new pane; leaving it saves.
  Type(bench.tui, "X");
  bench.Press(Event::F6);
  CHECK(Disk(bench, "c.md") == "Xgamma\n");
  Type(bench.tui, "Y");
  CHECK(bench.Screen()[0] == "Ybeta        │Xgamma");
  bench.Press(kPreviousPane);
  CHECK(Disk(bench, "b.md") == "Ybeta\n");
  // Tabs are those of the pane, and too little room is refused.
  bench.Press(kNextTab);
  CHECK(bench.Screen()[0] == "Ybeta        │Xgamma");
  bench.Press(Event::F6).Press(kSplit);
  CHECK(Says(bench, "no room"));
  Command(bench, "Split Down");
  CHECK(Says(bench, "Ybeta"));
  CHECK(Says(bench, "note"));
  CHECK(Says(bench, "Xgamma"));
  // Panes go away with their last tab, and their neighbour stays.
  bench.Press(Event::CtrlW);
  CHECK(bench.Screen()[0] == "note         │Xgamma");
  bench.Press(Event::CtrlW);
  CHECK(bench.Screen()[0] == "Xgamma");
  bench.Press(Event::CtrlW).Press(Event::F6);
  CHECK(Says(bench, "only one pane"));
}

TEST_CASE("splits: the arrangement is the one of the desktop") {
  Bench bench("note\n");
  OpenThree(bench);
  bench.Press(kSplit);
  mandua::Session wanted{Columns(Leaf({"n", "b"}, "b"), Leaf({"c"}, "c")), "c"};
  CHECK(Restarted(bench) == wanted);
  CHECK(bench.Screen()[0] == "beta         │gamma");
  // Dragging the line resizes, and a double click evens it.
  DragTo(bench, Pointer{45, 9}, Pointer{36, 9});
  CHECK(bench.Screen()[0] == "beta        │gamma");
  DragTo(bench, Pointer{44, 9}, Pointer{58, 9});
  CHECK(bench.Screen()[0] == "beta          │gamma");
  CHECK(Restarted(bench).layout.share == 950);
  Click(bench, Pointer{46, 9});
  Click(bench, Pointer{46, 9});
  CHECK(Restarted(bench) == wanted);
  // A note removed meanwhile leaves its pane empty.
  bench.tui.reset();
  std::filesystem::remove(bench.temporary.Path() / "c.md");
  Restarted(bench);
  CHECK(Restarted(bench) == mandua::Session{Leaf({"n", "b"}, "b"), "b"});
}

TEST_CASE("splits: where two panes do not fit, the focused one shows") {
  Bench bench("note\n");
  OpenThree(bench);
  bench.Press(kSplit);
  const auto narrow = [&] {
    auto screen = ftxui::Screen::Create(ftxui::Dimension::Fixed(50),
                                        ftxui::Dimension::Fixed(20));
    ftxui::Render(screen, bench.tui->Render());
    return screen.ToString();
  };
  CHECK(narrow().find("gamma") != std::string::npos);
  CHECK(narrow().find("beta") == std::string::npos);
  bench.Press(Event::F6);
  CHECK(narrow().find("beta") != std::string::npos);
  // What is not drawn cannot be clicked.
  Point(bench.tui, {47, 5}, Mouse::Left, Mouse::Pressed);
  CHECK(narrow().find("beta") != std::string::npos);
}

TEST_CASE("splits: a click goes to the pane and acts there") {
  Bench bench("note\n");
  Write(bench, "b.md", "- [ ] task\n\nend\n");
  OpenNote(bench, "b");
  bench.Press(kSplit);
  bench.Press(Event::F6);
  Type(bench.tui, "X");
  Click(bench, "☐");
  CHECK(Disk(bench) == "Xnote\n");
  Type(bench.tui, "Z");
  bench.Press(Event::CtrlS);
  CHECK(Disk(bench, "b.md").find("[x]") != std::string::npos);
  CHECK(Disk(bench).find('Z') == std::string::npos);
  // The wheel turns what is under it and leaves the focus alone.
  Point(bench.tui, {35, 6}, Mouse::WheelDown, Mouse::Pressed);
  Type(bench.tui, "W");
  bench.Press(Event::CtrlS);
  CHECK(Disk(bench) == "Xnote\n");
}

TEST_CASE("splits: tabs and notes are dragged to where they are shaded") {
  Bench bench("note\n");
  OpenThree(bench);
  bench.Press(Event::Escape, 2);
  const auto shaded = [&](Pointer at) {
    return bench.Frame().PixelAt(at.x, at.y).background_color ==
           mandua::Colours().selection;
  };
  // Along the tabs: "n b c" becomes "b n c".
  // Pressing "n" shows it, which moves "b" by the width of the cross.
  DragTo(bench, OnTabs(bench, "n"), Pointer{39, 3});
  CHECK(Tabs(bench) == "  b  n ×  c");
  // To the right side, shaded before the button is up.
  Point(bench.tui, OnTabs(bench, "n"), Mouse::Left, Mouse::Pressed);
  Point(bench.tui, {57, 10}, Mouse::Left, Mouse::Moved);
  CHECK(shaded({57, 10}));
  CHECK_FALSE(shaded({33, 10}));
  Point(bench.tui, {45, 9}, Mouse::Left, Mouse::Moved);
  CHECK_FALSE(shaded({45, 9}));
  Point(bench.tui, {57, 10}, Mouse::Left, Mouse::Moved);
  Point(bench.tui, {57, 10}, Mouse::Left, Mouse::Released);
  CHECK_FALSE(shaded({57, 10}));
  CHECK(bench.Screen()[0] == "gamma        │note");
  // A note of the list joins the pane it is dropped on, and is not opened
  // before: the tab of the preview would be lost.
  Write(bench, "d.md", "delta\n");
  DragTo(bench, Pointer{3, 7}, Pointer{38, 9});
  CHECK(bench.Screen()[0] == "delta        │note");
  CHECK(Restarted(bench).layout ==
        Columns(Leaf({"b", "c", "d"}, "d"), Leaf({"n"}, "n")));
  // The only tab of a pane cannot split it, but can leave it.
  DragTo(bench, Pointer{48, 3}, Pointer{57, 14});
  CHECK(bench.Screen()[0] == "delta        │note");
  DragTo(bench, Pointer{48, 3}, Pointer{38, 9});
  CHECK(bench.Screen()[0] == "note");
  CHECK(Restarted(bench).layout == Leaf({"b", "c", "d", "n"}, "n"));
}

TEST_CASE("splits: what happens to notes shows in every pane") {
  Bench bench("note\n");
  Write(bench, "f/b.md", "to [[n]]\n");
  OpenNote(bench, "b");
  bench.Press(kSplit).Press(Event::F6).Press(Event::F2);
  Name(bench, "main");
  CHECK(bench.Screen()[0] == "note         │to main");
  Write(bench, "f/b.md", "elsewhere\n");
  CHECK(bench.Screen()[0] == "note         │elsewhere");
  std::filesystem::remove(bench.temporary.Path() / "f/b.md");
  bench.tui->OnEvent(mandua::NotesChangedEvent());
  CHECK(bench.Screen()[0] == "note");
}

TEST_CASE("splits: a folder is trashed with the notes of several panes") {
  Bench bench("note\n");
  Write(bench, "f/b.md", "beta\n");
  Write(bench, "f/c.md", "gamma\n");
  OpenNote(bench, "b");
  OpenNote(bench, "c");
  bench.Press(kSplit).Press(Event::Escape, 2).Press(Event::ArrowLeft);
  Type(bench.tui, "dy");
  CHECK(Tabs(bench) == "  n ×");
  CHECK(bench.Screen()[0] == "note");
}

TEST_CASE("side preview: it follows typing and can be clicked") {
  Bench bench("**b**\n\n- [ ] t\n");
  bench.Press(kSidePreview);
  // Too narrow for columns, so it is below.
  CHECK(bench.Screen()[0] == "**b**");
  CHECK(Says(bench, "├───────────────────────────┤"));
  Type(bench.tui, "new ");
  const auto screen = bench.Screen();
  CHECK(std::count_if(screen.begin(), screen.end(), [](const auto& row) {
          return row.starts_with("new ");
        }) == 2);
  Command(bench, "Toggle Sidebar");
  auto wide = bench.Frame();
  CHECK(wide.PixelAt(29, 8).character == "│");
  Click(bench, Pointer{30, 7});
  CHECK(Disk(bench) == "new **b**\n\n- [x] t\n");
  bench.Press(kSidePreview);
  CHECK(bench.Frame().PixelAt(29, 8).character != "│");
}

TEST_CASE("side preview: a list starts at the edge, under its text") {
  Bench bench("- one two three four five six seven eight\n");
  bench.Press(kSidePreview);
  // In the preview below, the bullet is at its left edge (column 32 of the
  // bench), and the word that wrapped begins under the text of the item,
  // two columns after the bullet.
  const auto screen = bench.Frame();
  int bullet = -1;
  int word = -1;
  for (int y = 9; y < screen.dimy(); ++y) {
    for (int x = 0; x + 2 < screen.dimx(); ++x) {
      const auto& glyph = screen.PixelAt(x, y).character;
      if (glyph == "•") bullet = x;
      if (glyph == "s" && screen.PixelAt(x + 1, y).character == "i" &&
          screen.PixelAt(x + 2, y).character == "x") {
        word = x;
      }
    }
  }
  CHECK(bullet == 32);
  CHECK(word == bullet + 2);
}

TEST_CASE("side preview: it shows the part being worked on") {
  std::string body;
  for (int i = 100; i < 200; ++i) body += "line " + std::to_string(i) + "\n\n";
  Bench bench(body);
  bench.Press(kSidePreview);
  const auto times = [&](const std::string& wanted) {
    int count = 0;
    const auto screen = bench.Frame();
    for (int y = 5; y < 16; ++y) {
      std::string row;
      for (int x = 32; x < 40; ++x) row += screen.PixelAt(x, y).character;
      count += row == wanted ? 1 : 0;
    }
    return count;
  };
  CHECK(times("line 100") == 2);
  bench.Press(Event::Special("\x1b[1;5F"));
  bench.Frame();
  CHECK(times("line 199") == 2);
  bench.Press(Event::ArrowUp, 100);
  bench.Frame();
  CHECK(times("line 150") + times("line 149") >= 3);
}

TEST_CASE("files are picked from folders and inserted") {
  Bench bench("start \n");
  TemporaryDirectory outside;
  const auto root = std::filesystem::canonical(outside.Path());
  std::filesystem::create_directories(root / "in side" / "deep");
  std::ofstream(root / "in side" / "my report.pdf") << "report";
  std::ofstream(root / "in side" / ".secret") << "s";
  std::ofstream(root / "photo.png") << "png";
  bench.Press(Event::End);
  setenv("MANDUA_FILES", root.c_str(), 1);
  Command(bench, "Insert File...");
  CHECK(Says(bench, "in side/"));
  CHECK(Says(bench, "photo.png"));
  CHECK(Says(bench, "3 B"));
  Type(bench.tui, "side");
  CHECK_FALSE(Says(bench, "photo.png"));
  bench.Press(Event::Return);
  CHECK(Says(bench, "my report.pdf"));
  CHECK_FALSE(Says(bench, ".secret"));
  Type(bench.tui, ".s");
  CHECK(Says(bench, ".secret"));
  bench.Press(Event::Backspace, 2).Press(Event::Backspace);
  CHECK(Says(bench, "photo.png"));
  // Coming back, the folder left is selected.
  bench.Press(Event::Return);
  Type(bench.tui, "report");
  bench.Press(Event::Return);
  CHECK(bench.Saved() == "start [my-report.pdf](assets/my-report.pdf)\n");
  CHECK(Bytes(bench.temporary.Path() / "assets/my-report.pdf") == "report");
  // A pasted path, in the folder used last.
  Command(bench, "Insert File...");
  CHECK(Says(bench, "deep/"));
  bench.Paste((root / "photo.png").string());
  bench.Press(Event::Return);
  CHECK(bench.Saved().find("![") != std::string::npos);
  // What cannot be read is reported, and nothing is written.
  const auto before = bench.Saved();
  Command(bench, "Insert File...");
  std::filesystem::remove(root / "photo.png");
  Type(bench.tui, "photo");
  bench.Press(Event::Return);
  CHECK(Says(bench, "Not a file"));
  bench.Press(Event::Escape);
  CHECK(bench.Saved() == before);
  unsetenv("MANDUA_FILES");
}

TEST_CASE("terminal: Esc first stops editing and then leaves the note") {
  using Shape = ftxui::Screen::Cursor::Shape;
  Bench bench("one\ntwo\n");
  CHECK(Draw(bench.tui).find("EDIT") != std::string::npos);
  Type(bench.tui, "X");
  bench.Press(Event::Escape);
  CHECK(Bytes(bench.temporary.Path() / "n.md") == "Xone\ntwo\n");
  CHECK(Draw(bench.tui).find("NAVIGATE") != std::string::npos);
  auto cursor = bench.Frame().cursor();
  CHECK(cursor.shape == Shape::BlockBlinking);

  // The cursor moves and selects, and plain keys change nothing.
  bench.Press(Event::ArrowDown);
  CHECK(bench.Frame().cursor().y == cursor.y + 1);
  Type(bench.tui, "dq ");
  bench.Press(Event::Backspace).Press(Event::Delete).Press(Event::Tab);
  CHECK(Draw(bench.tui).find("Press i to edit") != std::string::npos);
  CHECK(bench.Saved() == "Xone\ntwo\n");
  bench.Press(Event::Home).Press(kShiftRight, 2).Press(Event::CtrlC);
  CHECK(bench.copied == "tw");
  // The first Esc drops the selection.
  bench.Press(Event::Escape);
  CHECK(Draw(bench.tui).find("NAVIGATE") != std::string::npos);

  Type(bench.tui, "iY");
  CHECK(bench.Saved() == "Xone\ntwYo\n");
  bench.Press(Event::Escape).Press(Event::Return);
  Type(bench.tui, "Z");
  CHECK(bench.Saved() == "Xone\ntwYZo\n");
  // Finding returns to the mode it started in.
  bench.Press(Event::Escape).Press(Event::CtrlF);
  Type(bench.tui, "one");
  bench.Press(Event::Escape);
  Type(bench.tui, "x");
  CHECK(bench.Saved() == "Xone\ntwYZo\n");

  bench.Press(Event::Escape, 2);
  // Back in the list, on its selected row.
  CHECK(bench.Frame().cursor().shape == Shape::BlockBlinking);
  // The next time starts editing.
  bench.Press(Event::Return);
  CHECK(bench.Frame().cursor().shape == Shape::BarBlinking);
}

TEST_CASE("terminal: a click while navigating only moves the cursor") {
  Bench bench("one two\n");
  bench.Press(Event::Escape);
  Click(bench, "two");
  Type(bench.tui, "x");
  CHECK(bench.Saved() == "one two\n");
  Type(bench.tui, "iX");
  CHECK(bench.Saved() == "one Xtwo\n");
}

TEST_CASE("terminal: a read-only note is left with one Esc") {
  Bench bench("\xff\n");
  Type(bench.tui, "i");
  CHECK(Draw(bench.tui).find("not a text note") != std::string::npos);
  bench.Press(Event::Escape);
  // Back in the list, on its selected row.
  CHECK(bench.Frame().cursor().shape ==
        ftxui::Screen::Cursor::Shape::BlockBlinking);
}

TEST_CASE("the top row tells the folder and how it is") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  auto places = mandua::CurrentPlaces();
  places.shown_notes = "/home/ana/notes";
  places.shown_home = "/home/ana";
  mandua::SetPlaces(places);
  mandua::sync::AutoStatus status;
  status.finished = true;
  std::string label = "Only on this computer";
  int asked = 0;
  mandua::TuiHost host;
  host.status = [&] {
    return label;
  };
  host.sync = [&] {
    return status;
  };
  host.request = [&] {
    ++asked;
  };
  const auto tui = mandua::MakeTui(workspace, [] {}, host);
  Draw(tui);
  auto shown = Draw(tui);
  CHECK(shown.find("~/notes") != std::string::npos);
  CHECK(shown.find("Only on this computer") != std::string::npos);
  tui->OnEvent(ftxui::Event::Character('s'));
  CHECK(asked == 0);
  CHECK(Draw(tui).find("connection code") != std::string::npos);
  tui->OnEvent(ftxui::Event::Escape);

  label = "Up to date";
  status.state = mandua::sync::AutoState::kIdle;
  shown = Draw(tui);
  CHECK(shown.find("Up to date") != std::string::npos);
  tui->OnEvent(ftxui::Event::Character('s'));
  CHECK(asked == 1);
}

TEST_CASE("diagrams: they are drawn where notes are read") {
  Bench bench(
      "# Plan\n\n```mermaid\nflowchart LR\n  A[One] --> B[Two]\n```\n\nend\n");
  Read(bench);
  auto shown = Joined(bench.Screen());
  CHECK(shown.find("One") != std::string::npos);
  CHECK(shown.find("\u250c") != std::string::npos);
  CHECK(shown.find("flowchart") == std::string::npos);
  CHECK(shown.find("end") != std::string::npos);
}

TEST_CASE("diagrams: broken ones show their source and why") {
  Bench bench("```mermaid\nflowchart LR\n  A[ --> B\n```\n");
  Read(bench);
  const auto shown = Joined(bench.Screen());
  CHECK(shown.find("flowchart LR") != std::string::npos);
  CHECK(shown.find("Not a valid diagram") != std::string::npos);
}

TEST_CASE("diagrams: they open whole, to move around") {
  std::string wide = "sequenceDiagram\n";
  for (char c = 'A'; c < 'H'; ++c) {
    wide += std::string("  Person") + c + "->>Person" +
            static_cast<char>(c + 1) + ": a long message\n";
  }
  Bench bench("```mermaid\n" + wide +
              "```\n\n```mermaid\npie\n  \"Q\" : 1\n```\n");
  Read(bench);
  bench.tui->OnEvent(Event::Character('z'));
  auto shown = Joined(bench.Screen());
  CHECK(shown.find("PersonA") != std::string::npos);
  CHECK(shown.find("PersonH") == std::string::npos);
  for (int i = 0; i < 200; ++i) bench.tui->OnEvent(Event::ArrowRight);
  shown = Joined(bench.Screen());
  CHECK(shown.find("PersonA") == std::string::npos);
  CHECK(shown.find("PersonH") != std::string::npos);
  // It stops at the edge, so one step back is seen at once.
  bench.tui->OnEvent(Event::ArrowLeft);
  CHECK(Joined(bench.Screen()) != shown);

  bench.tui->OnEvent(Event::Tab);
  CHECK(Joined(bench.Screen()).find("Q") != std::string::npos);
  bench.tui->OnEvent(Event::Tab);
  CHECK(Joined(bench.Screen()).find("PersonA") != std::string::npos);
  bench.tui->OnEvent(Event::Escape);
  // It is cut there, not squeezed.
  shown = Joined(bench.Screen());
  CHECK(shown.find("Wider than") != std::string::npos);
  CHECK(shown.find("│ PersonA │") != std::string::npos);
  // Its lines show once the cursor is in it.
  bench.tui->OnEvent(Event::Character('p'));
  CHECK(Joined(bench.Screen()).find("sequenceDiagram") == std::string::npos);
  bench.tui->OnEvent(Event::Return);
  CHECK(Joined(bench.Screen()).find("sequenceDiagram") != std::string::npos);
}

}  // namespace mandua::testing
