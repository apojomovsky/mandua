#include <chrono>
#include <optional>
#include <regex>
#include <string>
#include <thread>
#include <utility>

#include <catch2/catch_test_macros.hpp>
#include <ftxui/component/event.hpp>
#include <ftxui/component/mouse.hpp>
#include <ftxui/screen/screen.hpp>

#include "mandua/files.h"
#include "mandua/language.h"
#include "mandua/notes_folder.h"
#include "mandua/places.h"
#include "mandua/settings.h"
#include "mandua/sync/home_server.h"
#include "mandua/sync/http.h"
#include "mandua/sync/joiner.h"
#include "mandua/sync/pairing.h"
#include "mandua/sync/setup.h"
#include "mandua/sync/status.h"
#include "mandua/sync/sync.h"
#include "mandua/sync/vault.h"
#include "mandua/trash.h"

#include "terminal/tui.h"
#include "test_directory.h"
#include "test_server.h"

namespace {

using ftxui::Event;
using mandua::sync::AutoState;

constexpr const char* kPassphrase = "correct horse";

// The terminal app on a folder, with a synchronization that only counts.
struct App {
  explicit App(const std::filesystem::path& root, bool home = false)
      : workspace(root) {
    mandua::TuiHost host;
    host.home = home;
    host.open = [this](const std::filesystem::path& folder) {
      opened = folder;
    };
    host.sync = [this] {
      return status;
    };
    host.news = [this] {
      return std::exchange(news, {});
    };
    host.request = [this] {
      ++requests;
    };
    host.copy = [this](const std::string& text) {
      copied = text;
    };
    tui = mandua::MakeTui(
        workspace,
        [this] {
          ++quits;
        },
        host);
  }

  // Rows without styles.
  std::vector<std::string> Rows() const {
    auto screen = ftxui::Screen::Create(ftxui::Dimension::Fixed(80),
                                        ftxui::Dimension::Fixed(24));
    ftxui::Render(screen, tui->Render());
    std::vector<std::string> rows;
    for (int y = 0; y < 24; ++y) {
      std::string row;
      for (int x = 0; x < 80; ++x) {
        const auto& glyph = screen.PixelAt(x, y).character;
        row += glyph.empty() ? " " : glyph;
      }
      rows.push_back(row);
    }
    return rows;
  }

  bool Says(const std::string& text) const {
    for (const auto& row : Rows()) {
      if (row.find(text) != std::string::npos) return true;
    }
    return false;
  }

  // The first thing on the screen that looks like that.
  std::string Find(const std::string& pattern) const {
    for (const auto& row : Rows()) {
      std::smatch found;
      if (std::regex_search(row, found, std::regex(pattern))) {
        return found.str(1);
      }
    }
    return {};
  }

  // The column of the cursor, or -1 if there is none.
  int Cursor() const {
    auto screen = ftxui::Screen::Create(ftxui::Dimension::Fixed(80),
                                        ftxui::Dimension::Fixed(24));
    ftxui::Render(screen, tui->Render());
    const auto cursor = screen.cursor();
    return cursor.shape == ftxui::Screen::Cursor::Hidden ? -1 : cursor.x;
  }

  // Waits for the server.
  bool Shows(const std::string& text) const {
    // Making a key takes half a minute where nothing is optimized.
    for (int i = 0; i < 6000; ++i) {
      if (Says(text)) return true;
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return false;
  }

  // Waits for the first synchronization to be asked for, which happens
  // apart while the page of the recovery key is already shown.
  bool Asked() const {
    for (int i = 0; i < 6000; ++i) {
      if (requests > 0) return true;
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return false;
  }

  void Type(const std::string& text) const {
    for (const char c : text) tui->OnEvent(Event::Character(c));
  }

  void Press(const Event& event, int times = 1) const {
    for (int i = 0; i < times; ++i) tui->OnEvent(event);
  }

  void Paste(const std::string& text) const {
    tui->OnEvent(Event::Special("\x1b[200~"));
    tui->OnEvent(Event::Character(text));
    tui->OnEvent(Event::Special("\x1b[201~"));
  }

  void Command(const std::string& title) const {
    Type(">" + title);
    Press(Event::Return);
  }

  void Click(const std::string& text) const {
    const auto rows = Rows();
    for (int y = 0; y < 24; ++y) {
      const auto& row = rows[static_cast<std::size_t>(y)];
      const auto at = row.find(text);
      if (at == std::string::npos) continue;
      ftxui::Mouse mouse;
      mouse.button = ftxui::Mouse::Left;
      mouse.motion = ftxui::Mouse::Pressed;
      mouse.x = ftxui::string_width(row.substr(0, at));
      mouse.y = y;
      tui->OnEvent(Event::Mouse("", mouse));
      return;
    }
    FAIL("not on screen: " << text);
  }

  mandua::Workspace workspace;
  mandua::sync::AutoStatus status;
  int requests = 0;
  mandua::sync::SyncMessage news;
  int quits = 0;
  std::string copied;
  std::filesystem::path opened;
  ftxui::Component tui;
};

}  // namespace

TEST_CASE("terminal setup: a vault is created and shared with a second one") {
  TestServer server;
  const TemporaryDirectory first;
  const TemporaryDirectory second;
  {
    App app(first.Path());
    CHECK(app.Says("Start Here"));
    app.Press(Event::ArrowDown);
    app.Press(Event::Return);
    REQUIRE(app.Says("Have your notes on all your devices"));
    app.Click("I Have a Code");
    REQUIRE(app.Says("Type the code"));
    app.Paste(server.Code() + "\n");
    // Hidden, as everything that is secret.
    CHECK_FALSE(app.Says("mandua://"));
    app.Press(Event::Return);
    REQUIRE(app.Shows("Choose a passphrase"));
    const int empty = app.Cursor();
    CHECK(empty > 0);
    app.Type(kPassphrase);
    CHECK(app.Cursor() == empty + 13);
    // It is typed only once, so it is seen.
    CHECK(app.Says(kPassphrase));
    app.Press(Event::Return);
    REQUIRE(app.Shows("Save your recovery sheet"));
    REQUIRE(app.Asked());
    CHECK(app.requests == 1);

    // It cannot be lost by leaving.
    app.Press(Event::Escape);
    app.Press(Event::CtrlQ);
    CHECK(app.quits == 0);
    CHECK(app.Says("Save the recovery sheet first"));
    CHECK_FALSE(app.Says("Continue"));
    app.Click("Save the Sheet");
    CHECK(app.Says("Saved to"));
    CHECK(app.Says("Continue"));
    app.Click("Show the Key Instead");
    app.Click("Copy");
    CHECK(app.copied.size() == 71);
    app.Click("I Have It");
    REQUIRE(app.Says("First synchronization"));
    app.status = {AutoState::kSyncing, {}, {}};
    app.status.progress = mandua::sync::Progress{true, 3, 40};
    CHECK(app.Says("Sending 3 of 40 files"));
    app.status = {AutoState::kIdle, {}, {}};
    app.status.report.uploaded = {"a.md"};
    CHECK(app.Says("Synchronized: 0 files received, 1 sent."));
    app.Press(Event::Return);
    CHECK_FALSE(app.Says("First synchronization"));
    CHECK_FALSE(app.Says("Start Here"));

    app.Command("Devices");
    app.Type("c");
    REQUIRE(app.Says("Enter your passphrase"));
    app.Type(kPassphrase);
    app.Press(Event::Return);
    REQUIRE(app.Shows("Not on the Same Wi-Fi?"));
    app.Click("Not on the Same Wi-Fi?");
    REQUIRE(app.Says("Type this code on the other computer"));
    REQUIRE(app.Shows("Show the code"));
    app.Press(Event::Return);
    CHECK(mandua::sync::ParseConnectionCode(app.copied).fingerprint ==
          server.Access().fingerprint);
    CHECK_FALSE(app.Says(app.copied.substr(0, 60)));
    app.Click("Show the code");
    CHECK(app.Says(app.copied.substr(0, 60)));
    app.Press(Event::Escape);
    CHECK_FALSE(app.Says("Type this code"));
  }

  App app(second.Path());
  app.Type("s");
  app.Click("I Have a Code");
  REQUIRE(app.Says("Type the code"));
  app.Paste(server.Code());
  app.Press(Event::Return);
  REQUIRE(app.Shows("Unlock your notes"));
  app.Type("wrong horse");
  app.Press(Event::Return);
  CHECK(app.Shows("That is not the passphrase of your notes"));
  CHECK_FALSE(mandua::sync::LoadConfig(second.Path()));
  app.Click("Back");
  CHECK(app.Says("Type the code"));
  app.Press(Event::Return);
  REQUIRE(app.Shows("Unlock your notes"));
  app.Type(kPassphrase);
  app.Press(Event::Return);
  CHECK(app.Shows("First synchronization"));
  REQUIRE(app.Asked());
  CHECK(app.requests == 1);
  CHECK(mandua::sync::LoadConfig(second.Path()));
}

TEST_CASE("terminal setup: a phone is connected with its number") {
  const auto address = mandua::sync::AddressHere();
  if (address.empty() || address.starts_with("127.")) SKIP("No network here");
  const TemporaryDirectory computer;
  const TemporaryDirectory phone;
  App app(computer.Path());
  app.Click("Connect My Devices");
  app.Click("Add a Phone");
  REQUIRE(app.Says("Choose a passphrase"));
  app.Type(kPassphrase);
  app.Press(Event::Return);
  REQUIRE(app.Shows("Save your recovery sheet"));
  app.Press(Event::Escape);
  CHECK(app.Says("Save the recovery sheet first"));
  app.Click("Show the Key Instead");
  app.Click("I Have It");
  // A window of 24 rows is too small for the drawing.
  REQUIRE(app.Shows("The code does not fit here"));
  app.Click("Type It Instead");
  REQUIRE(app.Shows("Scan It Instead"));
  std::string code;
  for (const auto& row : app.Rows()) {
    for (std::size_t at = 0; at + 5 <= row.size(); ++at) {
      const auto group = row.substr(at, 5);
      if (group.find_first_not_of("0123456789ABCDEFGHJKMNPQRSTVWXYZ") ==
          std::string::npos) {
        code += group;
        at += 4;
      }
    }
  }
  const auto read = mandua::sync::ReadPairingCode(code);
  mandua::sync::PairingVisit visit(read);
  const auto number = visit.Ask("Pixel 9");
  REQUIRE(app.Shows("Pixel 9 wants to connect"));
  // It goes on with the fourth digit.
  app.Type(number);
  CHECK(visit.Enter(phone.Path()));
  REQUIRE(app.Shows("Your phone is connected"));
  app.Press(Event::Return);
  CHECK_FALSE(app.Says("Your phone is connected"));
  CHECK(app.Says("Also when you are away from home?"));
  app.Press(Event::Escape);
  // What served the phone goes on in the synchronization of the app.
  CHECK(app.requests == 2);
}

TEST_CASE("terminal setup: a server that does not answer can be corrected") {
  TestServer server;
  server.Stop();
  const TemporaryDirectory folder;
  mandua::WriteFileAtomically(folder.Path() / "n.md", "note\n");
  App app(folder.Path());
  CHECK_FALSE(app.Says("Start Here"));
  // From the settings, whose last row it is.
  app.Type(",");
  app.Press(Event::ArrowUp);
  app.Press(Event::ArrowDown, 30);
  app.Press(Event::Return);
  REQUIRE(app.Says("Have your notes on all your devices"));
  app.Click("I Have a Code");
  app.Paste("mandua://nothing");
  app.Press(Event::Return);
  CHECK(app.Says("The connection code is not complete"));
  app.Press(Event::Backspace, 20);
  app.Paste(server.Code());
  app.Press(Event::Return);
  CHECK(app.Shows("Cannot reach your always-on device"));

  // Nobody is asked for an address or a token here.
  CHECK_FALSE(app.Says("Address"));
  app.Press(Event::Escape);
  CHECK_FALSE(app.Says("Type the code"));
  CHECK(app.requests == 0);
  CHECK_FALSE(mandua::sync::LoadConfig(folder.Path()));
}

TEST_CASE("terminal setup: two computers begin with the one that has notes") {
  const auto address = mandua::sync::AddressHere();
  if (address.empty() || address.starts_with("127.")) SKIP("No network here");
  const TemporaryDirectory folder;
  App app(folder.Path());
  app.Command("Devices");
  app.Click("Add a Computer");
  REQUIRE(app.Says("Which computer has your notes?"));
  app.Click("The Other One");
  CHECK(app.Says("Type the code"));
  app.Press(Event::Escape);

  app.Command("Devices");
  app.Click("Add a Computer");
  app.Click("This One");
  REQUIRE(app.Says("Choose a passphrase"));
  app.Type(kPassphrase);
  app.Press(Event::Return);
  REQUIRE(app.Shows("Save your recovery sheet"));
  app.Click("Show the Key Instead");
  app.Click("I Have It");
  REQUIRE(app.Shows("Type this code on the other computer"));
  CHECK(app.Says("Both have"));

  SECTION("which types a short code") {
    const auto code = app.Find("((?:[0-9A-Z]{5}[ -]){8}[0-9A-Z]{5})");
    REQUIRE_FALSE(code.empty());
    const TemporaryDirectory other;
    mandua::WriteFileAtomically(other.Path() / "Ideas.md", "# Ideas\n");
    App second(other.Path());
    second.Type("s");
    second.Click("I Have a Code");
    // It goes on once it is whole.
    second.Type(code);
    REQUIRE(second.Shows("Send the notes of this computer too?"));
    second.Click("Send My Notes");
    REQUIRE(second.Shows("Type this number on the other computer"));
    const auto number = second.Find("  ([0-9]{4})  ");
    REQUIRE(app.Shows("Type the number that the other computer shows"));
    app.Type(number);
    CHECK(app.Shows("Your computers are connected"));
    CHECK(second.Shows("Also when you are away from home?"));
    CHECK(second.requests > 0);
  }
  SECTION("which is in another network") {
    app.Click("Not on the Same Wi-Fi?");
    REQUIRE(app.Shows("Show the code"));
    app.Press(Event::Return);
    CHECK(mandua::sync::ParseConnectionCode(app.copied).url.find(address) !=
          std::string::npos);
  }
  CHECK(app.requests > 0);
}

TEST_CASE("terminal setup: a device that nobody knows can begin again") {
  TestServer server;
  const TemporaryDirectory folder;
  server.Connect(folder.Path(), kPassphrase);
  // Another one was installed in its place.
  TestServer anew;
  auto config = mandua::sync::LoadConfig(folder.Path()).value();
  config.server.url = anew.Access().url;
  mandua::sync::SaveConfig(folder.Path(), config);
  CHECK_THROWS_AS(
      mandua::sync::Synchronize(
          folder.Path(), *mandua::sync::Connect(config.server), config.key),
      mandua::sync::Stranger);
  App app(folder.Path());
  app.Command("Devices");
  REQUIRE(app.Says("Connect this device again"));
  app.Click("None of Them Works");
  REQUIRE(app.Says("Begin again from this computer?"));
  // Pressing Enter once more does nothing of the sort.
  app.Press(Event::Return);
  CHECK(app.Says("Connect this device again"));
  app.Click("None of Them Works");
  app.Click("Begin Again");
  CHECK(app.Says("Choose a passphrase"));
}

TEST_CASE("terminal setup: a new folder can start here, and remembers it") {
  const TemporaryDirectory folder;
  {
    App app(folder.Path());
    app.Click("Start Here");
    CHECK_FALSE(app.Says("I already have notes"));
    CHECK(app.Says("Press n to write your first note"));
  }
  App app(folder.Path());
  CHECK_FALSE(app.Says("Start Here"));

  const TemporaryDirectory other;
  App writing(other.Path());
  writing.Type("nIdea");
  writing.Press(Event::Return);
  writing.Press(Event::Escape, 2);
  CHECK_FALSE(writing.Says("Start Here"));
}

TEST_CASE("terminal setup: a new folder begins on the home") {
  const TemporaryDirectory folder;
  {
    App app(folder.Path(), /*home=*/true);
    CHECK(app.Says("Your notes and tasks live with you"));
    CHECK(app.Says("There is no account"));
    // Writing needs no choice.
    app.Type("aBuy bread");
    app.Press(Event::Return);
    CHECK_FALSE(app.Says("Start Here"));
    CHECK(app.Says("Added to Inbox"));
  }
  const TemporaryDirectory other;
  App app(other.Path(), /*home=*/true);
  app.Click("Start Here");
  CHECK_FALSE(app.Says("There is no account"));
  // It is still the home.
  CHECK(app.Says("Space tick"));
}

TEST_CASE("terminal setup: a folder that has notes can be used") {
  const TemporaryDirectory config;
  const auto before = mandua::CurrentPlaces();
  auto places = before;
  places.config = config.Path();
  mandua::SetPlaces(places);
  const TemporaryDirectory folder;
  const TemporaryDirectory notes;
  mandua::WriteFileAtomically(notes.Path() / "a.md", "a");
  App app(folder.Path(), /*home=*/true);
  app.Press(Event::ArrowDown, 2);
  app.Press(Event::Return);
  REQUIRE(app.Says("Folder of notes:"));
  app.Paste((notes.Path() / "gone").string());
  app.Press(Event::Return);
  CHECK(app.Says("There is no folder"));
  app.Press(Event::Backspace, 5);
  app.Press(Event::Return);
  CHECK(app.Says("1 note there"));
  CHECK(app.opened.empty());
  app.Press(Event::Return);
  CHECK(app.opened == notes.Path());
  CHECK(mandua::IsNotesFolder(notes.Path()));
  mandua::SetPlaces(before);
}

TEST_CASE("terminal devices: they are listed, named and added") {
  TestServer server;
  const TemporaryDirectory here;
  const TemporaryDirectory there;
  auto places = mandua::CurrentPlaces();
  for (const auto* folder : {&there, &here}) {
    places.device_name = folder == &here ? "laptop" : "SM-G991B";
    mandua::SetPlaces(places);
    const auto config = server.Connect(folder->Path(), kPassphrase);
    mandua::sync::Synchronize(
        folder->Path(), *mandua::sync::Connect(config.server), config.key);
  }
  const App app(here.Path());
  app.Command("Devices");
  CHECK(app.Says("These devices share your notes"));
  // This one is there at once, and the others with the answer.
  CHECK(app.Says("laptop"));
  REQUIRE(app.Shows("In use lately"));
  CHECK(app.Says("This device"));
  CHECK(app.Says("Up to date"));

  // Changing one's mind changes nothing.
  app.Press(Event::ArrowDown);
  app.Press(Event::Return);
  app.Type("X");
  CHECK(app.Says("SM-G991BX"));
  app.Press(Event::Escape);
  CHECK_FALSE(app.Says("SM-G991BX"));

  app.Press(Event::Return);
  app.Press(Event::Backspace, 8);
  CHECK(app.Cursor() > 0);
  app.Paste("My phone\n");
  app.Press(Event::Return);
  REQUIRE(app.Shows("My phone"));
  CHECK_FALSE(app.Says("SM-G991B"));
  CHECK(app.Says("laptop"));

  SECTION("adding one shows the code") {
    app.Type("c");
    CHECK(app.Says("Enter your passphrase"));
  }
  SECTION("removing one is asked first") {
    app.Type("d");
    CHECK(app.Says("Remove My phone?"));
    CHECK(app.Says("screen lock"));
    app.Press(Event::Escape);
    CHECK(app.Says("Up to date"));
    app.Type("d");
    app.Type("y");
    REQUIRE(app.Shows("Up to date"));
    CHECK_FALSE(app.Says("My phone"));
    // This one is not removed from here.
    app.Type("d");
    CHECK_FALSE(app.Says("Remove"));
  }
  SECTION("removing one takes the yes of Spanish") {
    mandua::Speak("es");
    app.Type("d");
    const bool asked = app.Says("s quitar");
    app.Type("s");
    const bool removed = app.Shows("Sincronizado") && !app.Says("My phone");
    mandua::Speak("en");
    CHECK(asked);
    CHECK(removed);
  }
  SECTION("with the mouse") {
    app.Click("laptop");
    app.Click("laptop");
    app.Type("!");
    CHECK(app.Says("laptop!"));
    app.Press(Event::Escape);
    app.Click("Close");
    CHECK_FALSE(app.Says("These devices share"));
  }
  SECTION("closing it") {
    app.Press(Event::Escape);
    CHECK_FALSE(app.Says("These devices share"));
  }
}

TEST_CASE("terminal setup: a removed device is led to connecting again") {
  TestServer server;
  const TemporaryDirectory folder;
  server.Connect(folder.Path(), kPassphrase);
  App app(folder.Path());
  app.status = {AutoState::kFailed, "This device was removed", {}};
  app.status.refused = true;
  // First what it means, and then the form.
  app.Type("s");
  CHECK(app.Says("Your notes are safe here"));
  app.Press(Event::Escape);
  CHECK_FALSE(app.Says("Your notes are safe"));
  app.Type("s");
  app.Press(Event::Return);
  // Its devices are still there, as only the status said otherwise.
  CHECK(app.Says("These devices share your notes"));
  CHECK(app.requests == 0);
}

TEST_CASE("terminal setup: it asks about other networks, and explains it") {
  TestServer server(/*asks=*/true);
  const TemporaryDirectory folder;
  server.Connect(folder.Path(), kPassphrase);
  const TemporaryDirectory second;
  const auto away = [](const TemporaryDirectory& root) {
    return mandua::sync::LoadConfig(root.Path())->server.away;
  };
  {
    const App app(second.Path());
    app.Type("s");
    app.Click("I Have a Code");
    app.Paste(server.Code());
    app.Press(Event::Return);
    REQUIRE(app.Shows("Unlock your notes"));
    app.Type(kPassphrase);
    app.Press(Event::Return);
    REQUIRE(app.Shows("Also when you are away from home?"));
    // What is chosen by pressing Enter once more answers nothing.
    app.Press(Event::Return);
    CHECK(app.Says("Away from home"));
    CHECK(app.Says("This device"));
    CHECK_FALSE(app.Says("How it is encrypted"));
    app.Press(Event::PageDown, 15);
    CHECK(app.Says("You can change this whenever you want"));
    app.Press(Event::Escape);
    CHECK_FALSE(away(second).chosen);
    app.Click("Only at Home");
    CHECK(app.Shows("First synchronization"));
    CHECK(away(second).chosen);
    CHECK(away(second).relays.empty());
  }

  // And later, from the list of devices.
  const App app(second.Path());
  app.Command("Devices");
  CHECK(app.Says("Away from home: Only at home"));
  app.Type("w");
  CHECK(app.Says("Now: Only at home."));
  app.Click("My Own Relay...");
  app.Type("ftp://a");
  app.Press(Event::Return);
  CHECK(app.Says("A relay has an address such as"));
  app.Press(Event::Escape);
  CHECK_FALSE(app.Says("Now:"));
}

TEST_CASE("terminal devices: the passphrase of an update comes first") {
  TestServer server;
  const TemporaryDirectory folder;
  server.Connect(folder.Path(), kPassphrase);
  // As version 0.1.0 left it.
  auto config = mandua::sync::LoadConfig(folder.Path()).value();
  config.key.joining.clear();
  mandua::sync::SaveConfig(folder.Path(), config);
  const App app(folder.Path());
  app.Command("Devices");
  CHECK(app.Says("Enter your passphrase once"));
}

TEST_CASE("terminal setup: what was left out is listed, and tried again") {
  TestServer server;
  const TemporaryDirectory folder;
  server.Connect(folder.Path(), kPassphrase);
  App app(folder.Path());
  app.status.state = AutoState::kIdle;
  app.Type("s");
  // All is well, so it only synchronizes.
  CHECK(app.requests == 1);
  app.status.report.pending = {{"video.mp4", "It is too large."}};
  app.Type("s");
  CHECK(app.requests == 1);
  CHECK(app.Says("1 file needs a look"));
  CHECK(app.Says("video.mp4"));
  CHECK(app.Says("It is too large."));
  app.Press(Event::Return);
  CHECK(app.requests == 2);
  CHECK_FALSE(app.Says("video.mp4"));
}

TEST_CASE("terminal: an open note deleted elsewhere can be brought back") {
  const TemporaryDirectory folder;
  mandua::WriteFileAtomically(folder.Path() / "Plan.md", "the plan\n");
  mandua::WriteFileAtomically(folder.Path() / "Rest.md", "the rest\n");
  App app(folder.Path());
  app.Press(Event::Return);
  REQUIRE(app.Says("the plan"));
  app.Press(Event::Escape, 2);

  const auto deletion = mandua::MoveToTrash(folder.Path(), "Plan.md", true);
  app.news.text = "Removed Plan";
  app.news.removals = {{"Plan.md", deletion, "Pixel 8"}};
  app.Press(mandua::NotesChangedEvent());
  CHECK(app.Says("Plan was deleted on Pixel 8. It is in the trash"));
  // It stays, whatever else is done.
  app.Press(Event::ArrowDown);
  CHECK(app.Says("Plan was deleted on Pixel 8"));
  app.Type("u");
  CHECK(app.Says("the plan"));
  CHECK(std::filesystem::exists(folder.Path() / "Plan.md"));
  CHECK_FALSE(app.Says("was deleted on"));

  // One that was not open is only named.
  mandua::MoveToTrash(folder.Path(), "Rest.md", true);
  app.news.text = "Removed Rest";
  app.news.removals = {{"Rest.md", "any", "Pixel 8"}};
  app.Press(mandua::NotesChangedEvent());
  CHECK(app.Says("Removed Rest"));
  CHECK_FALSE(app.Says("was deleted on"));
}

TEST_CASE("terminal devices: without a server it offers to connect") {
  const TemporaryDirectory folder;
  mandua::WriteFileAtomically(folder.Path() / "a.md", "a");
  const App app(folder.Path());
  app.Command("Devices");
  CHECK(app.Says("Have your notes on all your devices"));
}
