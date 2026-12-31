#include <filesystem>
#include <random>
#include <string>

#include <catch2/catch_test_macros.hpp>
#include <ftxui/component/event.hpp>
#include <ftxui/component/mouse.hpp>

#include "bench.h"

namespace mandua::testing {

TEST_CASE("folders: they fold by key and by click") {
  Bench bench("n\n");
  Write(bench, "a/b/deep.md", "deep\n");
  Write(bench, "a/top.md", "top\n");
  bench.Press(Event::Escape, 2);
  const Rows open{" ▾ a", "   ▾ b", "     deep", "   top", " n"};
  CHECK(Sidebar(bench) == open);
  bench.Press(Event::ArrowUp, 2);
  CHECK(bench.Screen()[0] == "deep");
  // Out to the folder, fold it, and on to the one around.
  bench.Press(Event::ArrowLeft, 2);
  CHECK(Sidebar(bench) == Rows{" ▾ a", "   ▸ b", "   top", " n"});
  bench.Press(Event::ArrowLeft, 2);
  CHECK(Sidebar(bench) == Rows{" ▸ a", " n"});
  // The note stays on the right.
  CHECK(bench.Screen()[0] == "deep");
  bench.Press(Event::ArrowRight);
  CHECK(Sidebar(bench) == Rows{" ▾ a", "   ▸ b", "   top", " n"});
  bench.Press(Event::ArrowRight).Press(Event::Return);
  CHECK(Sidebar(bench) == open);
  Click(bench, "▾ a");
  CHECK(Sidebar(bench) == Rows{" ▸ a", " n"});
  // Search looks inside, and nothing folds there.
  Type(bench.tui, "/deep");
  CHECK(Sidebar(bench) == Rows{" ▾ a", "   ▾ b", "     deep"});
  bench.Press(Event::Return);
  Click(bench, "▾ b");
  bench.Press(Event::ArrowLeft);
  CHECK(Sidebar(bench).size() == 3);
  bench.Press(Event::Escape);
  CHECK(Sidebar(bench) == Rows{" ▸ a", " n"});
  // Editing the note shown unfolds what hides it, and goes on after a click.
  Click(bench, Pointer{32, 5});
  CHECK(Sidebar(bench) == open);
  Click(bench, "▾ a");
  Type(bench.tui, "X");
  CHECK(bench.Screen()[0] == "Xdeep");
}

TEST_CASE("folders: the cursor is on the selected row") {
  Bench bench("n\n");
  Write(bench, "a/b/deep.md", "deep\n");
  Write(bench, "a/top.md", "top\n");
  bench.Press(Event::Escape, 2);
  const auto at = [&] {
    return bench.Frame().cursor();
  };
  // On the row of the note that is open, and it follows the arrows. The
  // sidebar rows begin five lines down, as Sidebar() reads them.
  CHECK(Sidebar(bench).size() == 5);
  CHECK(at().shape == ftxui::Screen::Cursor::Shape::BlockBlinking);
  CHECK(at().y == 5 + 4);
  bench.Press(Event::ArrowUp);
  CHECK(at().y == 5 + 3);
  bench.Press(Event::ArrowUp);
  CHECK(at().y == 5 + 2);
}

TEST_CASE("folders: they are created, filled and removed") {
  Bench bench("n\n");
  bench.Press(Event::Escape, 2);
  Type(bench.tui, "f");
  Name(bench, "work/plans");
  CHECK(Sidebar(bench) == Rows{" ▾ work", "   ▾ plans", " n"});
  // A new note starts in the selected folder.
  Type(bench.tui, "n");
  Type(bench.tui, "first");
  bench.Press(Event::Return).Press(Event::Escape, 2);
  CHECK(Disk(bench, "work/plans/first.md") == "# first\n\n");
  Type(bench.tui, "f");
  Name(bench, "work/plans");
  CHECK(Says(bench, "New folder:"));
  CHECK(Says(bench, "already"));
  Name(bench, "empty");
  CHECK(Says(bench, "Created folder empty"));
  Type(bench.tui, "d");
  CHECK(Says(bench, "Removed folder empty"));
  CHECK_FALSE(std::filesystem::exists(bench.temporary.Path() / "empty"));
}

TEST_CASE("folders: a note goes to one that is chosen, and back") {
  Bench bench("n\n");
  Write(bench, "deep/er/x.md", "x\n");
  Write(bench, "other.md", "see [[n]]\n");
  // While editing too, with the text not yet saved.
  Type(bench.tui, "X");
  bench.Press(Event::Escape, 2);
  Type(bench.tui, "M");
  CHECK(Says(bench, "Move to:"));
  // It is in no folder already.
  CHECK_FALSE(Says(bench, "No folder"));
  Type(bench.tui, "er");
  bench.Press(Event::Return);
  CHECK(Disk(bench, "deep/er/n.md") == "Xn\n");
  CHECK(Says(bench, "1 note is in deep/er now"));
  CHECK(bench.Screen()[0] == "Xn");
  Type(bench.tui, "u");
  CHECK(Disk(bench, "n.md") == "Xn\n");
  CHECK_FALSE(std::filesystem::exists(bench.temporary.Path() / "deep/er/n.md"));
  // To a new one.
  Type(bench.tui, "M");
  Type(bench.tui, "new/place");
  bench.Press(Event::Return);
  CHECK(Disk(bench, "new/place/n.md") == "Xn\n");
  Type(bench.tui, "M");
  CHECK(Says(bench, "No folder"));
  bench.Press(Event::Escape);
  CHECK(Disk(bench, "new/place/n.md") == "Xn\n");
}

TEST_CASE("folders: several notes are marked and go together, and back") {
  Bench bench("n\n");
  for (const char* name : {"a", "b", "c"}) {
    Write(bench, std::string(name) + ".md", "x\n");
  }
  Write(bench, "deep/x.md", "x\n");
  bench.Press(Event::Escape, 2);
  Type(bench.tui, "/");
  bench.Press(Event::Escape);
  bench.Press(Event::ArrowUp, 9);
  // Folders come first, and are not marked.
  Type(bench.tui, " ");
  CHECK(Says(bench, "Only notes can be marked"));
  bench.Press(Event::ArrowDown, 2);
  Type(bench.tui, "   ");
  CHECK(Says(bench, "3 selected"));
  CHECK(Says(bench, "✓a"));
  CHECK(Says(bench, "✓c"));
  Type(bench.tui, "M");
  Type(bench.tui, "deep");
  bench.Press(Event::Return);
  CHECK(Says(bench, "3 notes are in deep now"));
  CHECK_FALSE(Says(bench, "✓"));
  for (const char* name : {"deep/a.md", "deep/b.md", "deep/c.md", "n.md"}) {
    CHECK(Disk(bench, name) == (name[0] == 'n' ? "n\n" : "x\n"));
  }
  Type(bench.tui, "u");
  CHECK(Says(bench, "3 notes are back"));
  CHECK(Disk(bench, "a.md") == "x\n");
  CHECK(Disk(bench, "c.md") == "x\n");
  CHECK_FALSE(std::filesystem::exists(bench.temporary.Path() / "deep/a.md"));

  bench.Press(Event::ArrowUp, 9).Press(Event::ArrowDown, 2);
  Type(bench.tui, "  ");
  bench.Press(Event::Escape);
  CHECK_FALSE(Says(bench, "✓"));
  bench.Press(Event::ArrowUp, 9).Press(Event::ArrowDown, 2);
  Type(bench.tui, "  ");
  bench.Press(Event::Delete);
  CHECK(Says(bench, "2 notes moved to the trash"));
  CHECK_FALSE(std::filesystem::exists(bench.temporary.Path() / "a.md"));
  CHECK_FALSE(std::filesystem::exists(bench.temporary.Path() / "b.md"));
  CHECK(Disk(bench, "c.md") == "x\n");
  Type(bench.tui, "u");
  CHECK(Says(bench, "2 notes are back"));
  CHECK(Disk(bench, "a.md") == "x\n");
  CHECK(Disk(bench, "b.md") == "x\n");
}

TEST_CASE("folders: one that goes out of sight is no longer marked") {
  Bench bench("n\n");
  Write(bench, "deep/x.md", "x\n");
  bench.Press(Event::Escape, 2);
  Type(bench.tui, "/");
  bench.Press(Event::Escape);
  bench.Press(Event::ArrowUp, 9).Press(Event::ArrowDown);
  Type(bench.tui, " ");
  CHECK(Says(bench, "1 selected"));
  bench.Press(Event::ArrowUp, 9).Press(Event::ArrowLeft);
  CHECK_FALSE(Says(bench, "selected"));
  bench.Press(Event::ArrowRight);
  CHECK_FALSE(Says(bench, "✓"));
}

TEST_CASE("folders: notes and folders are renamed and links follow") {
  Bench bench("see [[other]]\n");
  Write(bench, "f/other.md", "back to [[n]]\n");
  // While editing, the text not yet saved comes along.
  Type(bench.tui, "X");
  bench.Press(Event::F2);
  Name(bench, "f/other");
  CHECK(Says(bench, "already"));
  Name(bench, "g/main");
  CHECK(Disk(bench, "g/main.md") == "Xsee [[other]]\n");
  CHECK(Disk(bench, "f/other.md") == "back to [[main]]\n");
  Type(bench.tui, "Y");
  bench.Press(Event::Escape, 2);
  CHECK(Disk(bench, "g/main.md") == "XYsee [[other]]\n");
  CHECK(Sidebar(bench) == Rows{" ▾ f", "   other", " ▾ g", "   main"});

  bench.Press(Event::ArrowLeft);
  Type(bench.tui, "r");
  Name(bench, "f/inside");
  CHECK(Sidebar(bench) == Rows{" ▾ f", "   ▾ inside", "     main", "   other"});
  CHECK(bench.Screen()[0] == "XYsee other");
  Type(bench.tui, "r");
  Name(bench, "f/inside/itself");
  CHECK(Says(bench, "New name:"));
  bench.Press(Event::Escape);
  // The open note is still the same file.
  bench.Press(Event::ArrowRight).Press(Event::Return);
  Type(bench.tui, "Z");
  bench.Press(Event::Escape);
  CHECK(Disk(bench, "f/inside/main.md").starts_with("XYZ"));
}

TEST_CASE("folders: trash asks, and tells what a folder holds") {
  Bench bench("n\n");
  Write(bench, "f/a.md", "a\n");
  Write(bench, "f/b.md", "b\n");
  bench.Press(Event::Escape, 2).Press(Event::ArrowUp);
  Type(bench.tui, "c");
  CHECK(Disk(bench, "f/b copy.md") == "b\n");
  CHECK(Says(bench, "Created f/b copy"));
  // One note is back with one key, so nothing is asked.
  Type(bench.tui, "d");
  CHECK_FALSE(std::filesystem::exists(bench.temporary.Path() / "f/b copy.md"));
  CHECK(bench.Screen()[0] == "n");
  bench.Press(Event::ArrowUp).Press(Event::ArrowLeft);
  Type(bench.tui, "c");
  CHECK(Says(bench, "Only notes"));
  bench.Press(Event::Delete);
  CHECK(Says(bench, "Move \"f\" with 2 notes"));
  Type(bench.tui, "x");
  CHECK(Disk(bench, "f/a.md") == "a\n");
  Type(bench.tui, "dy");
  CHECK(Sidebar(bench) == Rows{" n"});
  const auto trash = mandua::ListTrash(bench.temporary.Path());
  REQUIRE(trash.size() == 2);
  CHECK(trash[0].path == "f");
  CHECK(Disk(bench, ".trash/" + trash[0].id + "/files/f/a.md") == "a\n");
  // Nothing is left to show.
  Type(bench.tui, "dy");
  CHECK(Says(bench, "No notes yet"));
  Type(bench.tui, "dcrp");
  bench.Press(Event::Return).Press(Event::ArrowLeft).Press(Event::ArrowDown);
}

TEST_CASE("folders: notes and folders are moved by dragging") {
  Bench bench("n\n");
  Write(bench, "a/x.md", "x\n");
  Write(bench, "b/y.md", "y\n");
  bench.Press(Event::Escape, 2);
  // Rows: a, x, b, y, n.
  const auto at = [](int row) {
    return Pointer{4, 5 + row};
  };
  DragTo(bench, at(4), at(0));
  CHECK(Sidebar(bench) == Rows{" ▾ a", "   n", "   x", " ▾ b", "   y"});
  CHECK(Says(bench, "Moved to a/n"));
  // Onto a note, the folder of that note; folders do not fold when dragged.
  DragTo(bench, at(3), at(1));
  CHECK(Sidebar(bench) == Rows{" ▾ a", "   ▾ b", "     y", "   n", "   x"});
  // Neither into itself nor where it already is, nor outside the list.
  DragTo(bench, at(0), at(2));
  DragTo(bench, at(4), at(0));
  DragTo(bench, at(4), {40, 8});
  CHECK(Sidebar(bench) == Rows{" ▾ a", "   ▾ b", "     y", "   n", "   x"});
  // Below everything means no folder, and a key cancels.
  Point(bench.tui, at(2), Mouse::Left, Mouse::Pressed);
  Point(bench.tui, at(8), Mouse::Left, Mouse::Moved);
  CHECK(Says(bench, "Move a/b/y to the top"));
  bench.Press(Event::Escape);
  Point(bench.tui, at(8), Mouse::Left, Mouse::Released);
  CHECK(Sidebar(bench).size() == 5);
  DragTo(bench, at(2), at(8));
  CHECK(Sidebar(bench) == Rows{" ▾ a", "   ▾ b", "   n", "   x", " y"});
  CHECK(Disk(bench, "y.md") == "y\n");
}

TEST_CASE("folders: any keys and clicks in the list keep every note") {
  const Event keys[] = {Event::ArrowUp,
                        Event::ArrowDown,
                        Event::ArrowLeft,
                        Event::ArrowRight,
                        Event::Return,
                        Event::Escape,
                        Event::Escape,
                        Event::Escape,
                        Event::Character("r"),
                        Event::Character("f"),
                        Event::Character("n"),
                        Event::Character("d"),
                        Event::Character("y"),
                        Event::Character("/"),
                        Event::Character("a"),
                        Event::Character("c"),
                        Event::Character("p"),
                        Event::Backspace,
                        Event::F2,
                        Event::CtrlN};
  // Long enough that the keys that edit cannot wear a note away.
  const auto body = [](const std::string& line) {
    std::string text;
    for (int i = 0; i < 40; ++i) text += line + "\n";
    return text;
  };
  std::mt19937 random(7);
  for (int round = 0; round < 12; ++round) {
    Bench bench(body("unique-n"));
    Write(bench, "a/x.md", body("unique-x"));
    Write(bench, "a/b/y.md", body("unique-y"));
    Write(bench, "c/z.md", body("unique-z"));
    bench.Press(Event::Escape, 2);
    for (int i = 0; i < 150; ++i) {
      if (random() % 3) {
        bench.Press(keys[random() % std::size(keys)]);
      } else {
        const Pointer at{4, 5 + static_cast<int>(random() % 8)};
        const Pointer to{4, 5 + static_cast<int>(random() % 8)};
        DragTo(bench, at, random() % 2 ? at : to);
      }
      bench.Frame();
    }
    bench.Press(Event::CtrlQ);
    CHECK(bench.quits == 1);
    // Trashed ones count too.
    std::string all;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(
             bench.temporary.Path())) {
      if (entry.path().extension() == ".md") all += Bytes(entry.path());
    }
    for (const std::string line : {"-n", "-x", "-y", "-z"}) {
      int found = 0;
      for (auto at = all.find(line); at != std::string::npos;
           at = all.find(line, at + 1)) {
        ++found;
      }
      CHECK(found >= 20);
    }
  }
}

}  // namespace mandua::testing
