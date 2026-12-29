#include "mandua/settings.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>

#include <catch2/catch_test_macros.hpp>

#include "mandua/files.h"
#include "mandua/notes_folder.h"
#include "mandua/places.h"

#include "test_directory.h"

TEST_CASE("every zoom step is larger than the one before, in round numbers") {
  CHECK(mandua::ZoomPercent(0) == 100);
  for (int zoom = mandua::kMinZoom + 1; zoom <= mandua::kMaxZoom; ++zoom) {
    CHECK(mandua::ZoomPercent(zoom) > mandua::ZoomPercent(zoom - 1));
    CHECK(mandua::ZoomPercent(zoom) % 5 == 0);
  }
  CHECK(mandua::ZoomPercent(99) == mandua::ZoomPercent(mandua::kMaxZoom));
}

TEST_CASE("Settings default to Vim mode off and persist") {
  TemporaryDirectory directory;
  const auto root = directory.Path();
  CHECK_FALSE(mandua::LoadSettings(root).vim_mode);
  mandua::Settings vim;
  vim.vim_mode = true;
  mandua::SaveSettings(root, vim);
  CHECK(mandua::LoadSettings(root).vim_mode);
  mandua::SaveSettings(root, {});
  CHECK_FALSE(mandua::LoadSettings(root).vim_mode);
}

TEST_CASE("every preference persists and is kept in range") {
  TemporaryDirectory directory;
  const auto root = directory.Path();
  mandua::Settings settings;
  settings.theme = "light";
  settings.accent = "green";
  settings.zoom = 3;
  settings.editor_font = "JetBrains Mono";
  settings.font_size = 16;
  settings.line_width = 900;
  settings.line_numbers = true;
  settings.word_wrap = false;
  settings.live_preview = false;
  settings.format_bar = false;
  settings.system_title_bar = true;
  settings.tab_width = 2;
  settings.autosave_ms = 2000;
  settings.sidebar_width = 320;
  settings.sidebar_visible = false;
  settings.maximized = true;
  settings.backlinks = true;
  settings.mouse = false;
  settings.stay_open = false;
  settings.told_stays = true;
  mandua::SaveSettings(root, settings);
  const auto loaded = mandua::LoadSettings(root);
  CHECK(loaded.light_theme);
  CHECK(loaded.accent == "green");
  CHECK(loaded.zoom == 3);
  CHECK(loaded.editor_font == "JetBrains Mono");
  CHECK(loaded.font_size == 16);
  CHECK(loaded.line_width == 900);
  CHECK(loaded.line_numbers);
  CHECK_FALSE(loaded.word_wrap);
  CHECK_FALSE(loaded.live_preview);
  CHECK_FALSE(loaded.format_bar);
  CHECK(loaded.system_title_bar);
  CHECK(loaded.tab_width == 2);
  CHECK(loaded.autosave_ms == 2000);
  CHECK(loaded.sidebar_width == 320);
  CHECK_FALSE(loaded.sidebar_visible);
  CHECK(loaded.maximized);
  CHECK(loaded.backlinks);
  CHECK_FALSE(loaded.mouse);
  CHECK_FALSE(loaded.stay_open);
  CHECK(loaded.told_stays);

  std::ofstream(root / ".mandua/settings")
      << "zoom=99\nfont_size=-1\ntab_width=many\nautosave_ms=1e9\n";
  const auto limited = mandua::LoadSettings(root);
  CHECK(limited.zoom == mandua::kMaxZoom);
  CHECK(limited.font_size == 8);
  CHECK(limited.tab_width == 4);
  CHECK(limited.autosave_ms == 800);
}

TEST_CASE("automatic sync is on unless turned off") {
  TemporaryDirectory directory;
  auto settings = mandua::LoadSettings(directory.Path());
  CHECK(settings.auto_sync);
  settings.auto_sync = false;
  mandua::SaveSettings(directory.Path(), settings);
  CHECK_FALSE(mandua::LoadSettings(directory.Path()).auto_sync);
}

TEST_CASE("a new folder starts with the preferences of the main one") {
  const TemporaryDirectory main;
  const TemporaryDirectory other;
  mandua::RememberNotesFolder(main.Path());
  mandua::Settings settings;
  settings.zoom = 2;
  settings.started_fresh = true;
  mandua::SaveSettings(main.Path(), settings);
  // Reading them writes nothing.
  CHECK(mandua::LoadSettings(other.Path()).zoom == 2);
  CHECK_FALSE(std::filesystem::exists(other.Path() / ".mandua"));
  mandua::AdoptSettings(other.Path());

  // From then on each has its own.
  settings.zoom = 1;
  mandua::SaveSettings(main.Path(), settings);
  mandua::AdoptSettings(other.Path());
  const auto loaded = mandua::LoadSettings(other.Path());
  CHECK(loaded.zoom == 2);
  // This one is about the notes.
  CHECK_FALSE(loaded.started_fresh);
  CHECK(mandua::LoadSettings(main.Path()).started_fresh);
}

TEST_CASE("preferences kept outside go back to the main folder") {
  const TemporaryDirectory main;
  const TemporaryDirectory other;
  mandua::RememberNotesFolder(main.Path());
  const auto outside = mandua::ConfigPath().parent_path() / "settings";
  std::ofstream(outside) << "vim=on\nzoom=2\n";
  std::filesystem::create_directories(main.Path() / ".mandua");
  SECTION("which has none") {}
  SECTION("which only tells how it started") {
    std::ofstream(main.Path() / ".mandua/settings") << "fresh=on\n";
  }
  SECTION("which has older ones") {
    std::ofstream(main.Path() / ".mandua/settings") << "zoom=1\nfresh=on\n";
  }
  const bool fresh = std::filesystem::exists(main.Path() / ".mandua/settings");

  mandua::AdoptSettings(other.Path());
  CHECK(mandua::LoadSettings(other.Path()).zoom == 2);
  // The main one still has to take them.
  CHECK(std::filesystem::exists(outside));
  CHECK(mandua::LoadSettings(main.Path()).zoom == 2);
  mandua::AdoptSettings(main.Path());
  CHECK_FALSE(std::filesystem::exists(outside));
  const auto loaded = mandua::LoadSettings(main.Path());
  CHECK(loaded.vim_mode);
  CHECK(loaded.zoom == 2);
  CHECK(loaded.started_fresh == fresh);
}

TEST_CASE("Settings ignore lines they do not understand") {
  TemporaryDirectory directory;
  const auto root = directory.Path();
  std::filesystem::create_directories(root / ".mandua");
  std::ofstream(root / ".mandua/settings", std::ios::binary)
      << "theme=x\nvim=on\r\n\n";
  CHECK(mandua::LoadSettings(root).vim_mode);
}

TEST_CASE("paths are shown from the home directory") {
  mandua::Places places;
  places.home = "/home/ana/";
  mandua::SetPlaces(places);
  CHECK(mandua::ShortPath("/home/ana/notes") == "~/notes");
  CHECK(mandua::ShortPath("/home/ana") == "~");
  CHECK(mandua::ShortPath("/home/anabel/notes") == "/home/anabel/notes");
  CHECK(mandua::ShortPath("/srv/notes/") == "/srv/notes");
  places.shown_home = "/srv";
  mandua::SetPlaces(places);
  CHECK(mandua::ShortPath("/srv/notes") == "~/notes");
}

TEST_CASE("the theme is that of the system until one is chosen") {
  mandua::Settings settings;
  mandua::ResolveTheme(settings, /*system_light=*/true);
  CHECK(settings.light_theme);
  mandua::ResolveTheme(settings, /*system_light=*/false);
  CHECK_FALSE(settings.light_theme);
  mandua::ToggleTheme(settings);
  CHECK(settings.theme == "light");
  CHECK(settings.light_theme);
  mandua::ResolveTheme(settings, /*system_light=*/false);
  CHECK(settings.light_theme);
  mandua::ToggleTheme(settings);
  CHECK(settings.theme == "dark");
  mandua::ResolveTheme(settings, /*system_light=*/true);
  CHECK_FALSE(settings.light_theme);
}
