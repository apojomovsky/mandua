#include "tui/tui.h"

#include <filesystem>
#include <fstream>
#include <string>

#include <catch2/catch_test_macros.hpp>
#include <ftxui/component/component.hpp>
#include <ftxui/component/event.hpp>
#include <ftxui/screen/screen.hpp>

#include "test_directory.h"

using ftxui::Event;

namespace {

void Type(const ftxui::Component& tui, const std::string& text) {
  for (const char c : text) tui->OnEvent(Event::Character(c));
}

std::string Draw(const ftxui::Component& tui) {
  auto screen = ftxui::Screen::Create(ftxui::Dimension::Fixed(100),
                                      ftxui::Dimension::Fixed(20));
  ftxui::Render(screen, tui->Render());
  return screen.ToString();
}

std::string Bytes(const std::filesystem::path& path) {
  std::ifstream input(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(input),
          std::istreambuf_iterator<char>()};
}

}  // namespace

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
  REQUIRE(Draw(tui).find("▾ work") != std::string::npos);

  Type(tui, "/zzz");
  REQUIRE(Draw(tui).find("No matching notes") != std::string::npos);
  tui->OnEvent(Event::Escape);

  Type(tui, "dx");
  REQUIRE(workspace.Read("work/Ideas").has_value());
  Type(tui, "dy");
  REQUIRE_FALSE(workspace.Read("work/Ideas").has_value());
  Type(tui, "q");
  REQUIRE(quits == 1);
}

TEST_CASE("changes arriving from elsewhere are shown without losing edits") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  workspace.Create("a");
  int requested = 0;
  auto tui = mandua::MakeTui(workspace, [] {},
                             {[] {
                                return std::string("Synced");
                              },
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

TEST_CASE("escape sequences in notes are neither drawn nor editable") {
  TemporaryDirectory temporary;
  const std::string original = "a\x1b]0;owned\x07";
  std::ofstream(temporary.Path() / "e.md", std::ios::binary) << original;
  mandua::Workspace workspace(temporary.Path());
  auto tui = mandua::MakeTui(workspace, [] {});
  tui->OnEvent(Event::Return);
  Type(tui, "x");
  tui->OnEvent(Event::CtrlS);
  REQUIRE(Draw(tui).find("\x1b]0") == std::string::npos);
  REQUIRE(Bytes(temporary.Path() / "e.md") == original);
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
  Type(tui, ",");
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
  REQUIRE(Draw(tui).find("## Plan") != std::string::npos);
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
  REQUIRE(Draw(tui).find("Save failed") != std::string::npos);
  tui->OnEvent(Event::CtrlQ);
  REQUIRE(quits == 1);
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
  Type(tui, "l");
  REQUIRE(Draw(tui).find("a: [[b]]") != std::string::npos);
  tui->OnEvent(Event::Return);
  Type(tui, "seen ");
  tui->OnEvent(Event::CtrlS);
  REQUIRE(workspace.Read("a") == "seen [[b]]\n");
}
