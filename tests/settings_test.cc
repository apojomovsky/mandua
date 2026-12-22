#include "mandua/settings.h"

#include <filesystem>
#include <fstream>

#include <catch2/catch_test_macros.hpp>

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
  settings.tab_width = 2;
  settings.autosave_ms = 2000;
  settings.sidebar_width = 320;
  settings.sidebar_visible = false;
  settings.backlinks = true;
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
  CHECK(loaded.tab_width == 2);
  CHECK(loaded.autosave_ms == 2000);
  CHECK(loaded.sidebar_width == 320);
  CHECK_FALSE(loaded.sidebar_visible);
  CHECK(loaded.backlinks);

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

TEST_CASE("the open notes are remembered in order") {
  TemporaryDirectory directory;
  const auto root = directory.Path();
  CHECK(mandua::LoadSession(root).empty());
  mandua::SaveSession(root, {"b", "work/Road map"});
  CHECK(mandua::LoadSession(root) ==
        std::vector<std::string>{"b", "work/Road map"});
}

TEST_CASE("Settings ignore lines they do not understand") {
  TemporaryDirectory directory;
  const auto root = directory.Path();
  std::filesystem::create_directories(root / ".mandua");
  std::ofstream(root / ".mandua/settings") << "theme=x\nvim=on\r\n\n";
  CHECK(mandua::LoadSettings(root).vim_mode);
}
