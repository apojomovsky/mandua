#if defined(__linux__)

#include <chrono>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <thread>

#include <catch2/catch_test_macros.hpp>
#include <ftxui/component/event.hpp>
#include <ftxui/screen/screen.hpp>

#include "mandua/sync/server_setup.h"

#include "terminal/setup_panel.h"
#include "test_directory.h"

namespace {

using ftxui::Event;
using mandua::SetupPanel;

std::string Shown(SetupPanel& panel) {
  auto screen = ftxui::Screen::Create(ftxui::Dimension::Fixed(80),
                                      ftxui::Dimension::Fixed(30));
  ftxui::Render(screen, panel.Draw(80, 30));
  return screen.ToString();
}

bool Says(SetupPanel& panel, const std::string& text) {
  const auto until =
      std::chrono::steady_clock::now() + std::chrono::seconds(20);
  while (Shown(panel).find(text) == std::string::npos) {
    if (std::chrono::steady_clock::now() > until) {
      UNSCOPED_INFO(Shown(panel));
      return false;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  return true;
}

void Type(SetupPanel& panel, const std::string& text) {
  for (const char c : text) panel.OnEvent(Event::Character(c));
  panel.OnEvent(Event::Return);
}

}  // namespace

TEST_CASE("an always-on device is set up from the terminal app", "[sync]") {
  const TemporaryDirectory notes;
  const TemporaryDirectory other;
  const auto ssh = other.Path() / "ssh";
  // It lets nobody in, or takes its time.
  std::ofstream(ssh) << "#!/bin/sh\ncase \"$*\" in *'-l wrong'*) echo "
                        "'Permission denied' >&2; exit 255 ;; esac\n"
                        "exec sleep 60\n";
  std::filesystem::permissions(ssh, std::filesystem::perms::owner_all);
  mandua::sync::ServerSetupOptions options;
  options.ssh = ssh.string();
  options.programs = other.Path();
  const auto setup = std::make_shared<mandua::sync::ServerSetup>(
      notes.Path(), nullptr, mandua::sync::KdfCost{1, 8U << 10U}, options);
  SetupPanel::Host host;
  host.server = [&setup](mandua::sync::ServerPurpose) {
    return setup;
  };
  const auto open = [&] {
    return std::make_shared<SetupPanel>(notes.Path(),
                                        SetupPanel::Purpose::kServer, host);
  };
  auto panel = open();
  REQUIRE(Says(*panel, "Choose a passphrase"));
  Type(*panel, "correct horse");
  REQUIRE(Says(*panel, "Save your recovery sheet"));
  // It is not lost by leaving.
  panel->OnEvent(Event::Escape);
  CHECK_FALSE(panel->Closed());
  panel->OnEvent(Event::Tab);
  panel->OnEvent(Event::Return);
  REQUIRE(Says(*panel, "I Have It"));
  panel->OnEvent(Event::Return);
  REQUIRE(Says(*panel, "Which computer is always on?"));

  Type(*panel, "192.0.2.50");
  Type(*panel, "wrong");
  Type(*panel, "river stone");
  // The answer may come before the panel is drawn again.
  const auto until =
      std::chrono::steady_clock::now() + std::chrono::seconds(20);
  while (setup->State().busy && std::chrono::steady_clock::now() < until) {
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
  REQUIRE(Says(*panel, "did not let you in"));
  CHECK(Shown(*panel).find("river stone") == std::string::npos);

  panel->OnEvent(Event::Tab);
  for (int i = 0; i < 5; ++i) panel->OnEvent(Event::Backspace);
  for (const char c : {'a', 'n', 'a'}) panel->OnEvent(Event::Character(c));
  // It was typed in its field.
  REQUIRE(Shown(*panel).find("wrong") == std::string::npos);
  panel->OnEvent(Event::Return);
  panel->OnEvent(Event::Return);
  REQUIRE(Says(*panel, "Setting up 192.0.2.50"));
  CHECK(Says(*panel, "Looking for it"));

  // It goes on without the panel, and can be cancelled from another.
  panel->OnEvent(Event::Escape);
  CHECK(panel->Closed());
  panel = open();
  REQUIRE(Says(*panel, "Setting up 192.0.2.50"));
  panel->OnEvent(Event::Tab);
  panel->OnEvent(Event::Return);
  CHECK(Says(*panel, "Cancelled"));
}

#endif
