#include "terminal/tui.h"

#include <filesystem>
#include <fstream>
#include <string>

#include <catch2/catch_test_macros.hpp>
#include <ftxui/component/event.hpp>
#include <ftxui/screen/screen.hpp>

#include "bench.h"
#include "test_directory.h"

namespace mandua::testing {

TEST_CASE("a note can be created, edited, searched and trashed by keyboard") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  int quits = 0;
  auto tui = mandua::MakeTui(workspace, [&] {
    ++quits;
  });

  Type(tui, "nwork/Ideas");
  tui->OnEvent(Event::Return);
  Type(tui, "hello");
  tui->OnEvent(Event::CtrlS);
  REQUIRE(workspace.Read("work/Ideas") == "# Ideas\n\nhello");
  tui->OnEvent(Event::Escape);
  tui->OnEvent(Event::Escape);
  REQUIRE(Draw(tui).find("▾ work") != std::string::npos);

  Type(tui, "/zzz");
  REQUIRE(Draw(tui).find("No matching notes") != std::string::npos);
  tui->OnEvent(Event::Escape);

  Type(tui, "d");
  REQUIRE_FALSE(workspace.Read("work/Ideas").has_value());
  Type(tui, "q");
  REQUIRE(quits == 1);
}

TEST_CASE(
    "the terminal app tells what arrived and which note has two versions") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  workspace.Create("a");
  mandua::sync::SyncMessage message;
  auto tui = mandua::MakeTui(workspace, [] {}, {.news = [&] {
                               return std::exchange(message, {});
                             }});
  const auto shows = [&](const char* text) {
    return Draw(tui).find(text) != std::string::npos;
  };
  message.text = "Received Groceries";
  tui->OnEvent(ftxui::Event::Custom);
  CHECK(shows("Received Groceries"));
  tui->OnEvent(ftxui::Event::ArrowDown);
  CHECK_FALSE(shows("Received Groceries"));

  message.notice = "Your version is in b-conflict";
  message.text = "Received Groceries";
  tui->OnEvent(mandua::NotesChangedEvent());
  CHECK(shows("b-conflict"));
  tui->OnEvent(ftxui::Event::Escape);
  CHECK_FALSE(shows("b-conflict"));

  message.notice = "Your version is in a-conflict";
  tui->OnEvent(mandua::NotesChangedEvent());
  tui->OnEvent(ftxui::Event::ArrowDown);
  CHECK(shows("a-conflict"));
  // While typing, Esc keeps its meaning.
  tui->OnEvent(ftxui::Event::Return);
  Type(tui, "i");
  CHECK(shows("a-conflict"));
  tui->OnEvent(ftxui::Event::Escape);
  CHECK(shows("a-conflict"));
  tui->OnEvent(ftxui::Event::Escape);
  CHECK_FALSE(shows("a-conflict"));
}

TEST_CASE("changes arriving from elsewhere are shown without losing edits") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  workspace.Create("a");
  int requested = 0;
  auto tui = mandua::MakeTui(workspace, [] {},
                             {.status =
                                  [] {
                                    return std::string("Synced");
                                  },
                              .request =
                                  [&] {
                                    ++requested;
                                  }});
  REQUIRE(Draw(tui).find("Synced") != std::string::npos);
  Type(tui, "s");
  REQUIRE(requested == 1);

  std::ofstream(temporary.Path() / "a.md") << "from elsewhere";
  std::ofstream(temporary.Path() / "new.md") << "another";
  tui->OnEvent(mandua::NotesChangedEvent());
  REQUIRE(Draw(tui).find("from elsewhere") != std::string::npos);
  REQUIRE(Draw(tui).find("new") != std::string::npos);

  tui->OnEvent(Event::Return);
  std::ofstream(temporary.Path() / "a.md") << "changed again";
  tui->OnEvent(mandua::NotesChangedEvent());
  REQUIRE(Draw(tui).find("changed again") != std::string::npos);

  Type(tui, "mine ");
  std::ofstream(temporary.Path() / "a.md") << "theirs";
  tui->OnEvent(mandua::NotesChangedEvent());
  REQUIRE(Draw(tui).find("mine ") != std::string::npos);
  tui->OnEvent(Event::CtrlS);
  REQUIRE(workspace.Read("a") == "theirs");
  REQUIRE(workspace.Read("a-conflict") == "mine changed again");
  // It names the note that changed, though the copy is the open one.
  tui->OnEvent(Event::ArrowRight);
  CHECK(Draw(tui).find("Another program changed a. What you wrote") !=
        std::string::npos);
}

TEST_CASE("quitting saves, and unmodified notes are left untouched") {
  TemporaryDirectory temporary;
  const std::string original = "# T\r\n\r\n\tindented\r\n";
  std::ofstream(temporary.Path() / "t.md", std::ios::binary) << original;
  mandua::Workspace workspace(temporary.Path());
  int quits = 0;
  auto tui = mandua::MakeTui(workspace, [&] {
    ++quits;
  });
  REQUIRE(Draw(tui).find('\t') == std::string::npos);
  tui->OnEvent(Event::Return);
  tui->OnEvent(Event::CtrlS);
  REQUIRE(Bytes(temporary.Path() / "t.md") == original);
  Type(tui, "x");
  tui->OnEvent(Event::CtrlQ);
  REQUIRE(quits == 1);
  REQUIRE(Bytes(temporary.Path() / "t.md") == "x" + original);
}

TEST_CASE("escape sequences in notes are never drawn, and are kept") {
  TemporaryDirectory temporary;
  const std::string original = "a\x1b]0;owned\x07";
  std::ofstream(temporary.Path() / "e.md", std::ios::binary) << original;
  mandua::Workspace workspace(temporary.Path());
  auto tui = mandua::MakeTui(workspace, [] {});
  tui->OnEvent(Event::Return);
  Type(tui, "x");
  tui->OnEvent(Event::CtrlS);
  REQUIRE(Draw(tui).find("\x1b]0") == std::string::npos);
  REQUIRE(Bytes(temporary.Path() / "e.md") == "x" + original);
}

TEST_CASE("the selected note stays visible in a long list") {
  TemporaryDirectory temporary;
  std::filesystem::create_directory(temporary.Path() / "f");
  for (int i = 100; i < 300; ++i) {
    std::ofstream(temporary.Path() / "f" / (std::to_string(i) + ".md")) << "x";
  }
  mandua::Workspace workspace(temporary.Path());
  auto tui = mandua::MakeTui(workspace, [] {});
  for (int i = 0; i < 150; ++i) tui->OnEvent(Event::ArrowDown);
  REQUIRE(Draw(tui).find("250") != std::string::npos);
}

TEST_CASE("Vim mode is toggled from the list, kept, and edits the file") {
  TemporaryDirectory temporary;
  std::ofstream(temporary.Path() / "v.md", std::ios::binary)
      << "ñandú uno\r\ndos\r\n";
  mandua::Workspace workspace(temporary.Path());
  auto tui = mandua::MakeTui(workspace, [] {});
  ToggleVim(tui);
  tui->OnEvent(Event::Return);
  REQUIRE(Draw(tui).find("NORMAL") != std::string::npos);

  Type(tui, "ciwche");
  tui->OnEvent(Event::Escape);
  Type(tui, "jdd");
  tui->OnEvent(Event::CtrlS);
  REQUIRE(Bytes(temporary.Path() / "v.md") == "che uno\r\n");

  Type(tui, "u");
  Type(tui, "u");
  tui->OnEvent(Event::CtrlS);
  REQUIRE(Bytes(temporary.Path() / "v.md") == "ñandú uno\r\ndos\r\n");
  tui->OnEvent(Event::CtrlR);
  tui->OnEvent(Event::CtrlS);
  REQUIRE(Bytes(temporary.Path() / "v.md") == "che uno\r\ndos\r\n");

  Type(tui, "ggVy");
  REQUIRE(Draw(tui).find("NORMAL") != std::string::npos);
  Type(tui, "v");
  REQUIRE(Draw(tui).find("VISUAL") != std::string::npos);
  tui->OnEvent(Event::Escape);
  // Esc in Normal mode saves and returns to the list.
  tui->OnEvent(Event::Escape);
  Type(tui, "q");

  auto reopened = mandua::MakeTui(workspace, [] {});
  reopened->OnEvent(Event::Return);
  REQUIRE(Draw(reopened).find("NORMAL") != std::string::npos);
}

TEST_CASE("a note can be read formatted and scrolled") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  std::string body = "## Plan\n\nsome **bold** words\n\n- [x] done\n\n";
  for (int i = 0; i < 30; ++i) body += "paragraph\n\n";
  body += "the \x1b]0;evil\x07 end\n";
  std::ofstream(temporary.Path() / "a.md", std::ios::binary) << body;
  auto tui = mandua::MakeTui(workspace, [] {});

  Type(tui, "p");
  auto screen = Draw(tui);
  REQUIRE(screen.find("Plan") != std::string::npos);
  REQUIRE(screen.find("## Plan") == std::string::npos);
  REQUIRE(screen.find("**") == std::string::npos);
  REQUIRE(screen.find("☑") != std::string::npos);
  REQUIRE(screen.find("end") == std::string::npos);

  for (int i = 0; i < 20; ++i) {
    tui->OnEvent(Event::PageDown);
    screen = Draw(tui);
  }
  REQUIRE(screen.find("end") != std::string::npos);
  REQUIRE(screen.find("\x1b]0;") == std::string::npos);
  // Scrolling stops at the end, so one step back moves at once.
  tui->OnEvent(Event::PageUp);
  REQUIRE(Draw(tui).find("end") == std::string::npos);

  Type(tui, "p");
  // Beside the list the note looks formatted too.
  screen = Draw(tui);
  REQUIRE(screen.find("Plan") != std::string::npos);
  REQUIRE(screen.find("## Plan") == std::string::npos);
  tui->OnEvent(Event::Return);
  REQUIRE(Draw(tui).find("## ") != std::string::npos);
  REQUIRE(Bytes(temporary.Path() / "a.md") == body);
}

TEST_CASE("a failed save keeps the buffer until quit is repeated") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  workspace.Create("a");
  int quits = 0;
  auto tui = mandua::MakeTui(workspace, [&] {
    ++quits;
  });
  tui->OnEvent(Event::Return);
  Type(tui, "x");
  std::filesystem::remove(temporary.Path() / "a.md");
  std::filesystem::create_directory(temporary.Path() / "a.md");
  tui->OnEvent(Event::CtrlQ);
  REQUIRE(quits == 0);
  REQUIRE(Draw(tui).find("Not saved. Ctrl+Q again discards your edits") !=
          std::string::npos);
  tui->OnEvent(Event::CtrlQ);
  REQUIRE(quits == 1);
}

TEST_CASE("what cannot be saved stays, is told, and is tried again") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  workspace.Create("a");
  workspace.Create("b");
  int pause = 0;
  mandua::TuiHost host;
  host.schedule = [&](int milliseconds) {
    pause = milliseconds;
  };
  auto tui = mandua::MakeTui(workspace, [] {}, host);
  tui->OnEvent(Event::Return);
  Type(tui, "x");
  using std::filesystem::perms;
  std::filesystem::permissions(temporary.Path(),
                               perms::owner_read | perms::owner_exec);
  tui->OnEvent(mandua::AutosaveEvent());
  CHECK(pause > 0);
  CHECK(pause <= 5000);
  const std::string told = "a is not saved: its folder cannot be written to";
  CHECK(Draw(tui).find(told) != std::string::npos);
  // Neither moving nor leaving hides it.
  tui->OnEvent(Event::ArrowRight);
  tui->OnEvent(Event::Escape);
  CHECK(Draw(tui).find(told) != std::string::npos);
  std::filesystem::permissions(temporary.Path(), perms::owner_all);
  tui->OnEvent(mandua::AutosaveEvent());
  CHECK(Draw(tui).find("is not saved") == std::string::npos);
  CHECK(Bytes(temporary.Path() / "a.md").find('x') != std::string::npos);
}

TEST_CASE("a note with two versions is marked until one is kept") {
  TemporaryDirectory temporary;
  std::ofstream(temporary.Path() / "Plan.md") << "theirs\n";
  std::ofstream(temporary.Path() / "Plan-conflict.md") << "mine\n";
  std::ofstream(temporary.Path() / "Quiet.md") << "alone\n";
  mandua::Workspace workspace(temporary.Path());
  auto tui = mandua::MakeTui(workspace, [] {});
  const auto shows = [&](const std::string& what) {
    return Draw(tui).find(what) != std::string::npos;
  };
  CHECK(shows("2 versions"));
  CHECK(shows("This note has two versions"));
  // Neither Esc nor time takes it away.
  tui->OnEvent(Event::Escape);
  CHECK(shows("This note has two versions"));
  CHECK(shows("theirs"));
  Type(tui, "x");
  CHECK(shows("mine"));
  CHECK(shows("This note has two versions"));
  Type(tui, "X");
  CHECK(shows("Keep this version of Plan"));
  Type(tui, "n");
  CHECK(workspace.Read("Plan") == "theirs\n");
  Type(tui, "X");
  Type(tui, "y");
  CHECK(workspace.Read("Plan") == "mine\n");
  CHECK_FALSE(workspace.Read("Plan-conflict"));
  CHECK(workspace.InTrash().size() == 1);
  CHECK_FALSE(shows("versions"));
  Type(tui, "x");
  CHECK(shows("only one version"));
}

TEST_CASE("F12 follows a link, as on the desktop") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  workspace.Create("a");
  std::ofstream(temporary.Path() / "a.md") << "[[b]]\n";
  auto tui = mandua::MakeTui(workspace, [] {});
  tui->OnEvent(Event::Return);
  tui->OnEvent(Event::F12);
  CHECK(workspace.Read("b") == "# b\n\n");
}

TEST_CASE("wiki links are followed and listed") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  workspace.Create("a");
  std::ofstream(temporary.Path() / "a.md") << "[[b]]\n";
  auto tui = mandua::MakeTui(workspace, [] {});

  tui->OnEvent(Event::Return);
  tui->OnEvent(Event::Special("\x1d"));
  REQUIRE(workspace.Read("b") == "# b\n\n");

  tui->OnEvent(Event::Escape);
  tui->OnEvent(Event::Escape);
  Type(tui, "l");
  REQUIRE(Draw(tui).find("a: [[b]]") != std::string::npos);
  tui->OnEvent(Event::Return);
  Type(tui, "seen ");
  tui->OnEvent(Event::CtrlS);
  REQUIRE(workspace.Read("a") == "seen [[b]]\n");
}

TEST_CASE("a note that a link made is taken back with one key") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  workspace.Create("a");
  std::ofstream(temporary.Path() / "a.md") << "[[b]]\n";
  auto tui = mandua::MakeTui(workspace, [] {});
  const Event follow = Event::Special("\x1d");

  tui->OnEvent(Event::Return);
  tui->OnEvent(follow);
  REQUIRE(workspace.Read("b"));
  CHECK(Draw(tui).find("Created b") != std::string::npos);
  tui->OnEvent(Event::CtrlZ);
  CHECK_FALSE(workspace.Read("b"));
  CHECK(workspace.InTrash().size() == 1);
  CHECK(Draw(tui).find("[[b]]") != std::string::npos);
  // Undoing what was typed in it does not take it away.
  tui->OnEvent(follow);
  Type(tui, "x");
  tui->OnEvent(Event::CtrlZ);
  tui->OnEvent(Event::CtrlZ);
  CHECK(workspace.Read("b"));
}

TEST_CASE("the cursor is always visible while text is edited") {
  using Shape = ftxui::Screen::Cursor::Shape;
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  std::string body =
      "alpha\n\nbe\xc3\xb1"
      "a\n";
  for (int i = 0; i < 40; ++i) body += "line\n";
  workspace.Create("a");
  workspace.Save("a", "# a\n\n", body + "last");
  auto tui = mandua::MakeTui(workspace, [] {});
  const auto cursor = [&] {
    auto screen = ftxui::Screen::Create(ftxui::Dimension::Fixed(100),
                                        ftxui::Dimension::Fixed(20));
    ftxui::Render(screen, tui->Render());
    return screen.cursor();
  };
  // The list it starts in has the cursor on its selected row.
  REQUIRE(cursor().shape == Shape::BlockBlinking);

  // Plain editing: a bar that follows the arrows.
  tui->OnEvent(Event::Return);
  const auto home = cursor();
  REQUIRE(home.shape == Shape::BarBlinking);
  tui->OnEvent(Event::ArrowRight);
  REQUIRE(cursor().x == home.x + 1);
  REQUIRE(cursor().y == home.y);
  tui->OnEvent(Event::Escape);
  tui->OnEvent(Event::Escape);

  // The search and the name of a new note have one too.
  Type(tui, "/");
  REQUIRE(cursor().shape == Shape::BarBlinking);
  REQUIRE(cursor().x < 10);
  tui->OnEvent(Event::Escape);
  Type(tui, "nab");
  REQUIRE(cursor().shape == Shape::BarBlinking);
  tui->OnEvent(Event::Escape);
  // Back in the list, on its selected row.
  REQUIRE(cursor().shape == Shape::BlockBlinking);

  // Vim: a block, or a bar while inserting.
  ToggleVim(tui);
  tui->OnEvent(Event::Return);
  REQUIRE(cursor().shape == Shape::BlockBlinking);
  // The place in the note is kept.
  REQUIRE(cursor().x == home.x + 1);
  Type(tui, "0");
  Type(tui, "i");
  REQUIRE(cursor().shape == Shape::BarBlinking);
  tui->OnEvent(Event::Escape);
  // Selecting: on the moving end, past a character of two bytes.
  Type(tui, "jjve");
  REQUIRE(cursor().shape == Shape::BlockBlinking);
  REQUIRE(cursor().x == home.x + 3);
  REQUIRE(cursor().y == home.y + 2);
  Type(tui, "o");
  REQUIRE(cursor().x == home.x);
  Type(tui, "k");
  REQUIRE(cursor().y == home.y + 1);
  REQUIRE(cursor().x == home.x);
  tui->OnEvent(Event::Escape);
  // The view follows it.
  REQUIRE(Draw(tui).find("last") == std::string::npos);
  Type(tui, "G");
  REQUIRE(Draw(tui).find("last") != std::string::npos);
  REQUIRE(cursor().shape == Shape::BlockBlinking);
  Type(tui, "vk");
  // The selection ends after the first letter.
  REQUIRE(Draw(tui).find("ast") != std::string::npos);
  REQUIRE(cursor().shape == Shape::BlockBlinking);
  tui->OnEvent(Event::Escape);
  // An empty note has a place to type as well.
  Type(tui, "ggVGd");
  REQUIRE(cursor().shape == Shape::BlockBlinking);
  REQUIRE(cursor().x == home.x);
  REQUIRE(cursor().y == home.y);
}

TEST_CASE("Vim searches, commands and the clipboard work in the terminal") {
  TemporaryDirectory temporary;
  std::ofstream(temporary.Path() / "v.md") << "one\n\ttwo\none\n";
  mandua::Workspace workspace(temporary.Path());
  std::string copied;
  mandua::TuiHost host;
  host.copy = [&](const std::string& text) {
    copied = text;
  };
  auto tui = mandua::MakeTui(workspace, [] {}, host);
  ToggleVim(tui);
  tui->OnEvent(Event::Return);
  Type(tui, "/tw");
  REQUIRE(Draw(tui).find("/tw") != std::string::npos);
  tui->OnEvent(Event::Return);
  Type(tui, "\"+yy");
  REQUIRE(copied == "\ttwo\n");
  Type(tui, "\"+p:%s/one/uno/");
  tui->OnEvent(Event::Return);
  REQUIRE(Draw(tui).find("2 replacements") != std::string::npos);
  Type(tui, ":w");
  tui->OnEvent(Event::Return);
  REQUIRE(Bytes(temporary.Path() / "v.md") == "uno\n\ttwo\n\ttwo\nuno\n");
  // Esc leaves the prompt first, and the note only after that.
  Type(tui, "/x");
  tui->OnEvent(Event::Escape);
  REQUIRE(Draw(tui).find("NORMAL") != std::string::npos);
  Type(tui, "x.:q");
  tui->OnEvent(Event::Return);
  REQUIRE(Draw(tui).find("NORMAL") == std::string::npos);
  REQUIRE(Bytes(temporary.Path() / "v.md") == "uno\n\ttwo\n\ttwo\no\n");
}

}  // namespace mandua::testing
