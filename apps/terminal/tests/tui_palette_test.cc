#include <filesystem>
#include <string>

#include <catch2/catch_test_macros.hpp>
#include <ftxui/component/event.hpp>
#include <ftxui/screen/screen.hpp>

#include "mandua/commands.h"
#include "mandua/notes_folder.h"

#include "bench.h"

namespace mandua::testing {

TEST_CASE("palette: notes are found, opened and created") {
  Bench bench("n\n");
  Write(bench, "work/Road map.md", "map\n");
  Type(bench.tui, "X");
  bench.Press(Event::CtrlP);
  CHECK(Disk(bench) == "Xn\n");
  CHECK(bench.Frame().cursor().shape != ftxui::Screen::Cursor::Shape::Hidden);
  Type(bench.tui, "rmap");
  CHECK(bench.Frame().cursor().shape != ftxui::Screen::Cursor::Shape::Hidden);
  CHECK(Says(bench, "Road map"));
  bench.Press(Event::Return);
  Type(bench.tui, "Y");
  bench.Press(Event::CtrlP).Press(Event::CtrlP);
  Type(bench.tui, "Z");
  CHECK(bench.Saved() == "Xn\n");
  CHECK(Disk(bench, "work/Road map.md") == "YZmap\n");
  // The last row creates what no note is called.
  bench.Press(Event::CtrlP);
  Type(bench.tui, "new/idea");
  CHECK(Says(bench, "Create \"new/idea\""));
  bench.Press(Event::ArrowDown, 9).Press(Event::Return);
  CHECK(Disk(bench, "new/idea.md") == "# idea\n\n");
  // Existing names are not offered again.
  bench.Press(Event::CtrlP);
  Type(bench.tui, "new/idea");
  CHECK_FALSE(Says(bench, "Create"));
  bench.Press(Event::Escape);
  Type(bench.tui, "still typing");
  bench.Press(Event::CtrlS);
  CHECK(Disk(bench, "new/idea.md") == "# idea\n\nstill typing");
}

TEST_CASE("palette: the keys of notes and commands go to and fro") {
  Bench bench("n\n");
  // As kitty writes Ctrl+Shift+P, as xterm does, and for all others F1.
  for (const auto& key : {Event::Special("\x1b[112;6u"),
                          Event::Special("\x1b[27;6;80~"), Event::F1}) {
    INFO(key.input());
    bench.Press(key);
    Type(bench.tui, "splri");
    CHECK(Says(bench, "Split Right"));
    bench.Press(Event::CtrlP);
    CHECK_FALSE(Says(bench, "Split Right"));
    Type(bench.tui, "zz");
    CHECK(Says(bench, "Create \"zz\""));
    bench.Press(key);
    CHECK(Says(bench, "New Note"));
    CHECK_FALSE(Says(bench, "Create"));
    // The same again closes it.
    bench.Press(key);
    CHECK_FALSE(Says(bench, "New Note"));
  }
  // Also from the view of what is due.
  bench.Press(Event::CtrlG).Press(Event::F1);
  CHECK(Says(bench, "New Note"));
  bench.Press(Event::Escape);
  CHECK(bench.Saved() == "n\n");
}

TEST_CASE("palette: every command of the terminal app is listed") {
  Bench bench("n\n");
  bench.Press(Event::Escape, 2);
  for (const auto& command : mandua::kCommands) {
    if (command.id == mandua::CommandId::kPalette) continue;
    const std::string title(command.title);
    Type(bench.tui, ">" + title);
    const auto screen = Plain(bench.Frame());
    const bool listed = screen.find(" " + title + " ") != std::string::npos;
    INFO(title);
    // The query itself has no blank before it.
    CHECK(listed == command.In(mandua::App::kTerminal));
    bench.Press(Event::Escape);
  }
}

TEST_CASE("palette: commands work on the text and keep what is selected") {
  Bench bench("one two\n");
  bench.Press(kShiftRight, 3);
  Command(bench, "Bold");
  CHECK(bench.Saved() == "**one** two\n");
  Command(bench, "Undo");
  CHECK(bench.Saved() == "one two\n");
  Command(bench, "Redo");
  Command(bench, "Select All");
  Command(bench, "Cut");
  CHECK(bench.copied == "**one** two\n");
  CHECK(bench.Saved().empty());
  Command(bench, "Paste");
  bench.Press(kCtrlHome);
  Command(bench, "Checklist");
  Command(bench, "Tick or Untick");
  CHECK(bench.Saved() == "- [x] **one** two\n");
  // From the list too, where editing starts.
  bench.Press(Event::Escape, 2);
  Command(bench, "Untick");
  CHECK(bench.Saved() == "- [ ] **one** two\n");

  Bench vim("one\ntwo\n", "vim=on\n");
  Command(vim, "Select All");
  Type(vim.tui, "d");
  CHECK(vim.Saved().empty());
}

TEST_CASE("palette: commands manage notes and settings") {
  Bench bench("n [[other]]\n");
  Write(bench, "f/other.md", "o\n");
  Command(bench, "Duplicate Note");
  Type(bench.tui, "X");
  CHECK(bench.Saved() == "n [[other]]\n");
  CHECK(Disk(bench, "n copy.md") == "Xn [[other]]\n");
  // Asked while editing, a no goes back to the text.
  Command(bench, "Move to Trash");
  Type(bench.tui, "nY");
  bench.Press(Event::CtrlS);
  CHECK(Disk(bench, "n copy.md") == "XYn [[other]]\n");
  Command(bench, "Move to Trash");
  Type(bench.tui, "y");
  CHECK_FALSE(std::filesystem::exists(bench.temporary.Path() / "n copy.md"));
  CHECK(bench.Screen()[0] == "n other");
  Command(bench, "Toggle Live Preview");
  CHECK(bench.Screen()[0] == "n [[other]]");
  Command(bench, "Toggle Live Preview");
  Command(bench, "Copy Note Path");
  CHECK(bench.copied ==
        std::filesystem::absolute(bench.temporary.Path() / "n.md").string());
  Command(bench, "Follow Link");
  bench.Press(Event::Return);
  CHECK(bench.Screen()[0] == "o");
  Type(bench.tui, "Z");
  Command(bench, "Toggle Preview");
  CHECK(Disk(bench, "f/other.md") == "Zo\n");
  CHECK(Says(bench, "p source"));
  Click(bench, "▾ f");
  Command(bench, "Reveal Note");
  CHECK(Sidebar(bench) == Rows{" ▾ f", "   other", " n"});
  Command(bench, "About");
  CHECK(Says(bench, "Compiler"));
  bench.Press(Event::Escape);
  CHECK_FALSE(Says(bench, "Compiler"));
  Command(bench, "Quit");
  CHECK(bench.quits == 1);
}

TEST_CASE("palette: text is found, shown and opened where it is") {
  Bench bench("n\n");
  Write(bench, "work/Road map.md", "# Road map\n");
  Write(bench, "Trip.md", "# Trip\n\none\ntwo\nthree\nfour\nthe map, a road\n");
  bench.Press(Event::CtrlP);
  Type(bench.tui, "road map");
  CHECK(Says(bench, "In the text"));
  // The first is chosen, and the heading cannot be.
  const auto wide = [&] {
    auto screen = ftxui::Screen::Create(ftxui::Dimension::Fixed(120),
                                        ftxui::Dimension::Fixed(20));
    ftxui::Render(screen, bench.tui->Render());
    return Plain(screen);
  };
  CHECK(wide().find("four") == std::string::npos);
  bench.Press(Event::ArrowDown);
  CHECK(wide().find("four") != std::string::npos);
  Click(bench, "In the text");
  CHECK(Says(bench, "In the text"));
  bench.Press(Event::Return);
  Type(bench.tui, "X");
  CHECK(bench.Press(Event::CtrlS).Saved() == "n\n");
  CHECK(Disk(bench, "Trip.md") ==
        "# Trip\n\none\ntwo\nthree\nfour\nthe Xmap, a road\n");
  // Up from the first goes to the last.
  bench.Press(Event::CtrlP);
  Type(bench.tui, "road map");
  bench.Press(Event::ArrowUp).Press(Event::Return);
  CHECK(Disk(bench, "road map.md") == "# road map\n\n");
}

TEST_CASE("palette: going back to the previous note takes two keys") {
  Bench bench("n\n");
  Write(bench, "a.md", "a\n");
  Write(bench, "b.md", "b\n");
  for (const char* name : {"a", "b"}) {
    bench.Press(Event::CtrlP);
    Type(bench.tui, name);
    bench.Press(Event::Return);
  }
  for (const char* expected : {"a", "b", "a"}) {
    bench.Press(Event::CtrlP).Press(Event::Return);
    CHECK(bench.Screen()[0] == expected);
  }
}

TEST_CASE("palette: the mouse picks, scrolls and closes it") {
  Bench bench("n\n");
  Write(bench, "other.md", "o\n");
  bench.Press(Event::CtrlP);
  Click(bench, " other  ");
  CHECK(bench.Screen()[0] == "o");
  bench.Press(Event::CtrlP);
  Click(bench, Pointer{58, 18});
  Type(bench.tui, "X");
  CHECK(bench.Screen()[0] == "Xo");
  // Without notes, commands say so instead of failing.
  bench.Press(Event::Escape, 2);
  Type(bench.tui, "dydy");
  for (const auto& command : mandua::kCommands) {
    if (!command.In(mandua::App::kTerminal)) continue;
    // This one brings a note back.
    if (command.id == mandua::CommandId::kRestore) continue;
    Command(bench, std::string(command.title));
    bench.Frame();
    bench.Press(Event::Escape, 2);
  }
  CHECK(Says(bench, "No notes yet"));
}

TEST_CASE("palette: a note is exported where one says") {
  Bench bench("# Title\n");
  const auto out = bench.temporary.Path() / "out";
  std::filesystem::create_directories(out);
  // What is on the screen is what is exported, although nothing saved it yet.
  Type(bench.tui, "X");
  Command(bench, "Export to PDF");
  CHECK(Says(bench, "Export for Page to: ~/n.pdf"));
  bench.Press(Event::Tab);
  CHECK(Says(bench, "Export for Phone to: ~/n.pdf"));
  bench.Press(Event::Tab);
  CHECK(Says(bench, "Export for Custom to:"));
  bench.Press(Event::Tab, 2);
  Name(bench, (out / "mine").string());
  CHECK(Disk(bench) == "X# Title\n");
  CHECK(Disk(bench, "out/mine.pdf").starts_with("%PDF-"));
  CHECK(mandua::ExportProfile() == "phone");
  // One goes on writing, and the folder is offered the next time.
  Type(bench.tui, "Y");
  CHECK(bench.Saved() == "XY# Title\n");
  Command(bench, "Export to PDF");
  Write(bench, "out/n.pdf", "of another\n");
  bench.Press(Event::Return);
  CHECK(Says(bench, "again replaces it"));
  CHECK(Disk(bench, "out/n.pdf") == "of another\n");
  bench.Press(Event::Return);
  CHECK(Disk(bench, "out/n.pdf").starts_with("%PDF-"));
  // Another name has to be confirmed again.
  Command(bench, "Export to PDF");
  bench.Press(Event::Return);
  Name(bench, (out / "mine").string());
  CHECK(Says(bench, "again replaces it"));
  bench.Press(Event::Escape);
  Command(bench, "Export to PDF");
  Name(bench, (out / "none" / "x.pdf").string());
  CHECK(Says(bench, "There is no folder"));
}

TEST_CASE("palette: a copy of all notes is saved and brought back") {
  Bench bench("# Title\n");
  const TemporaryDirectory outside;
  const auto file = (outside.Path() / "mine.zip").string();
  Type(bench.tui, "X");
  Command(bench, "Save a Copy");
  CHECK(Says(bench, "Save a copy to:"));
  // It would be one more of the notes.
  Name(bench, (bench.temporary.Path() / "mine.zip").string());
  CHECK(Says(bench, "outside your notes"));
  Name(bench, file);
  CHECK(Says(bench, "now also in"));
  CHECK(std::filesystem::exists(file));

  Command(bench, "Save a Copy");
  Name(bench, file);
  CHECK(Says(bench, "again replaces it"));
  bench.Press(Event::Escape);

  Type(bench.tui, "Y");
  Command(bench, "Bring Back a Copy");
  Name(bench, file);
  CHECK(Says(bench, "1 note is back, 1 bes"));
  CHECK(Disk(bench) == "XY# Title\n");
  CHECK(Disk(bench, "n copy.md") == "X# Title\n");
  Command(bench, "Bring Back a Copy");
  Name(bench, (outside.Path() / "gone.zip").string());
  CHECK(Says(bench, "Cannot read"));
}

}  // namespace mandua::testing
