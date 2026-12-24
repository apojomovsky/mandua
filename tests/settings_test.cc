#include "mandua/settings.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>

#include <catch2/catch_test_macros.hpp>

#include "mandua/files.h"
#include "mandua/notes_folder.h"

#include "test_directory.h"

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
  settings.light_theme = true;
  settings.accent = "green";
  settings.zoom = 3;
  settings.editor_font = "JetBrains Mono";
  settings.font_size = 16;
  settings.line_width = 900;
  settings.line_numbers = true;
  settings.word_wrap = false;
  settings.live_preview = false;
  settings.format_bar = false;
  settings.tab_width = 2;
  settings.autosave_ms = 2000;
  settings.sidebar_width = 320;
  settings.sidebar_visible = false;
  settings.backlinks = true;
  settings.mouse = false;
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
  CHECK(loaded.tab_width == 2);
  CHECK(loaded.autosave_ms == 2000);
  CHECK(loaded.sidebar_width == 320);
  CHECK_FALSE(loaded.sidebar_visible);
  CHECK(loaded.backlinks);
  CHECK_FALSE(loaded.mouse);

  std::ofstream(mandua::ConfigPath().parent_path() / "settings")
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

TEST_CASE("preferences are the same in every folder") {
  const TemporaryDirectory one;
  const TemporaryDirectory other;
  mandua::Settings settings;
  settings.vim_mode = true;
  settings.started_fresh = true;
  mandua::SaveSettings(one.Path(), settings);
  CHECK(mandua::LoadSettings(one.Path()).started_fresh);
  const auto loaded = mandua::LoadSettings(other.Path());
  CHECK(loaded.vim_mode);
  // This one is about the folder.
  CHECK_FALSE(loaded.started_fresh);
}

TEST_CASE("the preferences of an earlier folder become those of the user") {
  const TemporaryDirectory first;
  const TemporaryDirectory second;
  for (const auto* folder : {&first, &second}) {
    std::filesystem::create_directories(folder->Path() / ".mandua");
  }
  std::ofstream(first.Path() / ".mandua/settings")
      << "vim=on\nzoom=2\nfresh=on\n";
  std::ofstream(second.Path() / ".mandua/settings") << "vim=off\nzoom=1\n";
  // Reading them decides nothing.
  CHECK(mandua::LoadSettings(second.Path()).zoom == 1);
  CHECK(mandua::LoadSettings(first.Path()).zoom == 2);
  mandua::AdoptSettings(first.Path());
  CHECK(mandua::LoadSettings(first.Path()).started_fresh);
  mandua::AdoptSettings(second.Path());
  const auto loaded = mandua::LoadSettings(second.Path());
  CHECK(loaded.vim_mode);
  CHECK(loaded.zoom == 2);
  CHECK_FALSE(loaded.started_fresh);
}

TEST_CASE("Settings ignore lines they do not understand") {
  TemporaryDirectory directory;
  const auto root = directory.Path();
  std::filesystem::create_directories(root / ".mandua");
  std::ofstream(root / ".mandua/settings") << "theme=x\nvim=on\r\n\n";
  CHECK(mandua::LoadSettings(root).vim_mode);
}

TEST_CASE("paths are shown from the home directory") {
  const char* home = std::getenv("HOME");
  const std::string before = home == nullptr ? "" : home;
  setenv("HOME", "/home/ana/", 1);
  CHECK(mandua::ShortPath("/home/ana/notes") == "~/notes");
  CHECK(mandua::ShortPath("/home/ana") == "~");
  CHECK(mandua::ShortPath("/home/anabel/notes") == "/home/anabel/notes");
  CHECK(mandua::ShortPath("/srv/notes/") == "/srv/notes");
  setenv("MANDUA_HOST_HOME", "/srv", 1);
  CHECK(mandua::ShortPath("/srv/notes") == "~/notes");
  unsetenv("MANDUA_HOST_HOME");
  setenv("HOME", before.c_str(), 1);
}
