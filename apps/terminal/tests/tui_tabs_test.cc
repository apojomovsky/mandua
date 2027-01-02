#include <filesystem>
#include <string>

#include <catch2/catch_test_macros.hpp>
#include <ftxui/component/event.hpp>
#include <ftxui/component/mouse.hpp>

#include "mandua/pane_layout.h"
#include "mandua/places.h"
#include "mandua/settings.h"

#include "bench.h"
#include "terminal/tui.h"

namespace mandua::testing {

TEST_CASE("tabs: browsing reuses one tab, and working on notes keeps them") {
  Bench bench("n\n");
  Write(bench, "b.md", "b\n");
  Write(bench, "c.md", "c\n");
  CHECK(Tabs(bench) == "  n ×");
  bench.Press(Event::Escape, 2).Press(Event::ArrowUp);
  CHECK(Tabs(bench) == "  n  c ×");
  CHECK(bench.Frame().PixelAt(OnTabs(bench, "c").x, 3).italic);
  bench.Press(Event::ArrowUp);
  CHECK(Tabs(bench) == "  n  b ×");
  // One click and typing keeps it too.
  Click(bench, Pointer{40, 5});
  CHECK(bench.Frame().PixelAt(OnTabs(bench, "b").x, 3).italic);
  Type(bench.tui, "X");
  CHECK_FALSE(bench.Frame().PixelAt(OnTabs(bench, "b").x, 3).italic);
  OpenNote(bench, "c");
  CHECK(Tabs(bench) == "  n  b  c ×");
  CHECK(Disk(bench, "b.md").find('X') != std::string::npos);
  // Showing one again adds nothing, and undo is still there.
  bench.Press(Event::Escape, 2).Press(Event::ArrowUp);
  CHECK(Tabs(bench) == "  n  b ×  c");
  bench.Press(Event::Return).Press(Event::CtrlZ);
  CHECK(bench.Screen()[0] == "b");
  bench.Press(Event::CtrlS);
  CHECK(Disk(bench, "b.md") == "b\n");
}

TEST_CASE("folders stay folded after creating a note and starting again") {
  Bench bench("n\n");
  Write(bench, "a/x.md", "x\n");
  Write(bench, "b/c/y.md", "y\n");
  Write(bench, "d/z.md", "z\n");
  bench.Restart();
  Click(bench, "▾ a");
  Click(bench, "▾ d");
  bench.Press(Event::CtrlN);
  Type(bench.tui, "d/new");
  bench.Press(Event::Return);
  bench.Press(Event::Escape, 2);
  Where(bench, "▸ a");
  Where(bench, "▾ d");
  Where(bench, "▾ c");
  bench.Restart();
  Where(bench, "▸ a");
  Where(bench, "▾ d");
  Command(bench, "Collapse All Folders");
  Where(bench, "▸ a");
  Where(bench, "▸ b");
  Where(bench, "▸ d");
}

TEST_CASE("list: the order is chosen, tells ages and lasts") {
  Bench bench("n\n");
  const auto days_ago = [&](const char* file, int days) {
    Write(bench, file, "x\n");
    std::filesystem::last_write_time(
        bench.temporary.Path() / file,
        std::filesystem::file_time_type::clock::now() -
            std::chrono::hours(24 * days));
  };
  days_ago("Chapter 10.md", 0);
  days_ago("Chapter 2.md", 400);
  days_ago("work/Plan.md", 1);
  bench.Restart();
  // In the list, as tabs have the same names above it.
  const auto row_of = [&](const std::string& name) {
    const auto screen = bench.Frame();
    for (int y = 0; y < screen.dimy(); ++y) {
      std::string row;
      for (int x = 0; x < 28; ++x) {
        const auto& glyph = screen.PixelAt(x, y).character;
        row += glyph.empty() ? " " : glyph;
      }
      if (row.find(name + ' ') != std::string::npos) return y;
    }
    FAIL("Not in the list: " + name);
    return 0;
  };
  const auto above = [&](const char* one, const char* other) {
    return row_of(one) < row_of(other);
  };
  CHECK(above("Chapter 2", "Chapter 10"));
  bench.Press(Event::Character('o'));
  Where(bench, "Name, A to Z");
  bench.Press(Event::ArrowDown).Press(Event::ArrowDown).Press(Event::Return);
  Where(bench, "Sorted: Last changed, newest first");
  CHECK(above("Plan", "Chapter 10"));
  CHECK(above("Chapter 10", "Chapter 2"));
  Where(bench, "Yesterday");
  Where(bench, "Now");
  bench.Restart();
  CHECK(above("Chapter 10", "Chapter 2"));
  // Writing in a note takes it to the top.
  OpenNote(bench, "Chapter 2");
  Type(bench.tui, "Z");
  bench.Press(mandua::AutosaveEvent());
  CHECK(above("Chapter 2", "Chapter 10"));
  bench.Press(Event::Escape, 2);
  Command(bench, "Sort Notes...");
  Type(bench.tui, "Z to A");
  bench.Press(Event::Return);
  Where(bench, "Sorted: Name, Z to A");
  CHECK(above("Chapter 10", "Chapter 2"));
}

TEST_CASE("tabs: keys and clicks switch, close and reopen them") {
  Bench bench("n\n");
  Write(bench, "f/b.md", "b\n");
  Write(bench, "c.md", "c\n");
  OpenNote(bench, "f/b");
  OpenNote(bench, "c");
  bench.Press(kNextTab);
  CHECK(bench.Screen()[0] == "n");
  Type(bench.tui, "X");
  bench.Press(kPreviousTab);
  CHECK(Disk(bench) == "Xn\n");
  CHECK(bench.Screen()[0] == "c");
  bench.Press(
      Event::Special("\x1b"
                     "2"));
  CHECK(bench.Screen()[0] == "b");
  bench.Press(
      Event::Special("\x1b"
                     "9"));
  Type(bench.tui, "Y");
  bench.Press(Event::Escape, 2).Press(Event::Tab);
  CHECK(bench.Screen()[0] == "c");
  bench.Press(Event::TabReverse);
  CHECK(bench.Screen()[0] == "Yb");
  // Folding hides the note of a tab, which can still be shown.
  Click(bench, "▾ f");
  Click(bench, OnTabs(bench, "c"));
  Click(bench, OnTabs(bench, "b"));
  CHECK(bench.Screen()[0] == "Yb");
  CHECK(Sidebar(bench)[0] == " ▸ f");

  Click(bench, OnTabs(bench, "×"));
  CHECK(Tabs(bench) == "  n  c ×");
  Point(bench.tui, OnTabs(bench, "n"), Mouse::Middle, Mouse::Pressed);
  CHECK(Tabs(bench) == "  c ×");
  Type(bench.tui, "t");
  CHECK(Tabs(bench) == "  c  n ×");
  Type(bench.tui, "tt");
  CHECK(Tabs(bench) == "  c  n  b ×");
  CHECK(Says(bench, "No closed tab"));
  Command(bench, "Close Other Tabs");
  CHECK(Tabs(bench) == "  b ×");
  bench.Press(Event::CtrlW);
  CHECK(Tabs(bench).empty());
  CHECK(Says(bench, "Select a note"));
  bench.Press(Event::CtrlW);
  // A change from elsewhere does not open anything, but Enter does.
  bench.tui->OnEvent(mandua::NotesChangedEvent());
  CHECK(Tabs(bench).empty());
  bench.Press(Event::ArrowDown).Press(Event::Return);
  Type(bench.tui, "Z");
  CHECK_FALSE(Tabs(bench).empty());
}

TEST_CASE("tabs: Vim closes them, and what it copied goes along") {
  Bench bench("one\n", "vim=on\n");
  Write(bench, "b.md", "b\n");
  Type(bench.tui, "yy");
  OpenNote(bench, "b");
  Type(bench.tui, "p:q");
  bench.Press(Event::Return);
  CHECK(Disk(bench, "b.md") == "b\none\n");
  CHECK(Tabs(bench) == "  n ×");
  Type(bench.tui, "x:wq");
  bench.Press(Event::Return);
  CHECK(Disk(bench) == "ne\n");
  CHECK(Tabs(bench).empty());
}

TEST_CASE("tabs: Vim commands work in the note and in the list") {
  Bench bench("one\n", "vim=on\n");
  Write(bench, "b.md", "b\n");
  CHECK(Says(bench, "Alt+V"));
  Type(bench.tui, "x:w");
  bench.Press(Event::Return);
  CHECK(Disk(bench) == "ne\n");
  CHECK(Says(bench, "Saved n"));
  // Another note, by its name.
  Type(bench.tui, ":e b");
  bench.Press(Event::Return).Press(Event::Return);
  CHECK(Tabs(bench).find("b ×") != std::string::npos);
  Type(bench.tui, "gT:q!");
  bench.Press(Event::Return);
  CHECK(Says(bench, "Notes save"));
  Type(bench.tui, "x");
  // Esc once more than needed leads to the list, where they work too.
  bench.Press(Event::Escape, 2);
  Type(bench.tui, ":w");
  bench.Press(Event::Return);
  CHECK(Says(bench, "Saved n"));
  CHECK(Disk(bench) == "e\n");
  Type(bench.tui, ":frob");
  bench.Press(Event::Return);
  CHECK(Says(bench, "Not a command: frob"));
  Type(bench.tui, ":q");
  bench.Press(Event::Escape);
  CHECK(bench.quits == 0);
  Type(bench.tui, ":wq");
  bench.Press(Event::Return);
  CHECK(bench.quits == 1);
}

TEST_CASE("tabs: they follow renames, trash and changes from elsewhere") {
  Bench bench("n\n");
  Write(bench, "f/a.md", "a [[n]]\n");
  Write(bench, "f/b.md", "b\n");
  OpenNote(bench, "f/a");
  OpenNote(bench, "f/b");
  bench.Press(Event::CtrlW);
  bench.Press(Event::Escape, 2);
  bench.Press(Event::ArrowLeft);
  Type(bench.tui, "r");
  Name(bench, "g");
  Type(bench.tui, "t");
  CHECK(Tabs(bench) == "  n  a  b ×");
  CHECK(Says(bench, "g/b"));
  // Renaming one note rewrites the link in the tab of another.
  bench
      .Press(Event::Special("\x1b"
                            "1"))
      .Press(Event::F2);
  Name(bench, "main");
  bench.Press(
      Event::Special("\x1b"
                     "2"));
  CHECK(bench.Screen()[0] == "a main");
  std::filesystem::remove(bench.temporary.Path() / "main.md");
  bench.tui->OnEvent(mandua::NotesChangedEvent());
  CHECK(Tabs(bench) == "  a ×  b");
  Click(bench, "▾ g");
  Type(bench.tui, "dy");
  CHECK(Tabs(bench).empty());
}

TEST_CASE("tabs: many of them stay reachable around the one shown") {
  Bench bench("n\n");
  for (int i = 10; i < 30; ++i) {
    Write(bench, "note" + std::to_string(i) + ".md", "x\n");
    OpenNote(bench, "note" + std::to_string(i));
  }
  CHECK(Tabs(bench).starts_with("‹"));
  CHECK(Tabs(bench).find("note29 ×") != std::string::npos);
  bench.Press(kNextTab);
  CHECK(Tabs(bench).starts_with("  n × "));
  CHECK(Tabs(bench).ends_with("›"));
  for (int i = 10; i < 30; ++i) {
    bench.Press(kNextTab);
    CHECK(Tabs(bench).find("note" + std::to_string(i) + " ×") !=
          std::string::npos);
  }
}

TEST_CASE("tabs: they are open again next time, in the panes they had") {
  Bench bench("n\n");
  Write(bench, "b.md", "b\n");
  Write(bench, "c.md", "c\n");
  const auto root = bench.temporary.Path();
  const auto again = [&] {
    bench.tui.reset();
    bench.tui = mandua::MakeTui(*bench.workspace, [] {});
    bench.Frame();
  };
  OpenNote(bench, "b");
  Type(bench.tui, "unsaved ");
  // The terminal went away: nothing is lost.
  again();
  CHECK(Disk(bench, "b.md") == "unsaved b\n");
  CHECK(Tabs(bench) == "  n  b ×");
  CHECK_FALSE(bench.Frame().PixelAt(OnTabs(bench, "n").x, 3).italic);
  // A preview is not kept beside others, but alone it is.
  bench.Press(Event::ArrowDown);
  CHECK(Tabs(bench) == "  n  b  c ×");
  again();
  CHECK(Tabs(bench) == "  n  b ×");
  Type(bench.tui, "ww");
  bench.Press(Event::ArrowDown);
  again();
  CHECK(bench.Frame().PixelAt(34, 3).italic);

  using mandua::PaneLayout;
  mandua::Session split;
  split.layout.kind = PaneLayout::Kind::kColumns;
  split.layout.share = 300;
  split.layout.parts = {{PaneLayout::Kind::kTabs, 500, {}, {"n"}, "n"},
                        {PaneLayout::Kind::kTabs, 500, {}, {"b"}, "b"}};
  split.focused = "b";
  bench.tui.reset();
  mandua::SaveSession(root, split);
  again();
  CHECK(Tabs(bench) == "  n × │  b ×");
  again();
  CHECK(mandua::LoadSession(root) == split);
  OpenNote(bench, "c");
  again();
  split.layout.parts[1].notes = {"b", "c"};
  split.layout.parts[1].shown = split.focused = "c";
  CHECK(mandua::LoadSession(root) == split);
}

TEST_CASE("settings: each one changes at once and is stored") {
  Bench bench("- one\n\n**b**\n");
  bench.Press(Event::Escape, 2);
  // What the desktop stores meanwhile stays.
  auto stored = mandua::LoadSettings(bench.temporary.Path());
  stored.zoom = 5;
  mandua::SaveSettings(bench.temporary.Path(), stored);
  const auto background = [&] {
    return bench.Frame().PixelAt(40, 12).background_color;
  };
  const auto dark = background();
  Type(bench.tui, ",");
  CHECK(Says(bench, "Accent colour"));
  CHECK(Says(bench, "more below"));
  const std::string sheet = Plain(bench.Frame());
  CHECK(sheet.find("Language") < sheet.find("Vim mode"));
  // Where it says so, a click shows more and changes nothing.
  Click(bench, "more below");
  CHECK(mandua::LoadSettings(bench.temporary.Path()).theme ==
        mandua::Settings().theme);
  bench.Press(Event::ArrowUp, 30);
  // Whatever is selected is in sight.
  for (const std::string name :
       {"Language", "Vim mode", "Theme", "Accent colour", "Live preview",
        "Line numbers", "Word wrap", "Tab width", "Autosave delay",
        "List beside the editor", "Mouse", "Automatic sync", "Remind of tasks",
        "Open on Home", "Erase from the trash"}) {
    CHECK(Says(bench, name));
    bench.Press(Event::ArrowDown);
  }
  bench.Press(Event::ArrowUp, 30);
  bench.Press(Event::ArrowDown);
  for (int i = 0; i < 11; ++i) {
    bench.Press(Event::Return);
    bench.Press(Event::ArrowDown);
  }
  bench.Press(Event::Escape);
  stored = mandua::LoadSettings(bench.temporary.Path());
  CHECK(stored.zoom == 5);
  CHECK(stored.vim_mode);
  CHECK(stored.light_theme);
  CHECK(stored.accent == "violet");
  CHECK_FALSE(stored.live_preview);
  CHECK(stored.line_numbers);
  CHECK_FALSE(stored.word_wrap);
  CHECK(stored.tab_width == 8);
  CHECK(stored.autosave_ms == 900);
  CHECK_FALSE(stored.sidebar_visible);
  CHECK_FALSE(stored.mouse);
  CHECK_FALSE(stored.auto_sync);
  CHECK(background() != dark);
  CHECK(bench.Screen()[0] == "1 - one");
  // The list only shows for choosing notes.
  const auto listed = Sidebar(bench);
  bench.Press(Event::Return);
  CHECK(Sidebar(bench) != listed);
  bench.Press(Event::Escape, 2);
  CHECK(Sidebar(bench) == listed);
  bench.Press(Event::CtrlB).Press(Event::Return);
  CHECK(Sidebar(bench) == listed);

  // Backwards, by click, and closed by a click outside.
  Command(bench, "Settings");
  bench.Press(Event::ArrowDown, 3).Press(Event::ArrowLeft, 2);
  CHECK(mandua::LoadSettings(bench.temporary.Path()).accent == "orange");
  Click(bench, "Tab width");
  CHECK(mandua::LoadSettings(bench.temporary.Path()).tab_width == 2);
  Click(bench, Pointer{58, 18});
  CHECK_FALSE(Says(bench, "Tab width"));
  Command(bench, "Toggle Light Theme");
  CHECK(background() == dark);
}

}  // namespace mandua::testing
