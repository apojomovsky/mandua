#include "mandua/settings.h"

#include <algorithm>
#include <charconv>
#include <iterator>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include "mandua/files.h"
#include "mandua/note_order.h"
#include "mandua/notes_folder.h"

namespace mandua {
namespace {

struct Flag {
  const char* key;
  bool Settings::* field;
};

struct Number {
  const char* key;
  int Settings::* field;
  int low;
  int high;
};

struct Name {
  const char* key;
  std::string Settings::* field;
};

constexpr Flag kFlags[] = {
    {"vim", &Settings::vim_mode},
    {"line_numbers", &Settings::line_numbers},
    {"wrap", &Settings::word_wrap},
    {"sidebar", &Settings::sidebar_visible},
    {"maximized", &Settings::maximized},
    {"autosync", &Settings::auto_sync},
    {"stay_open", &Settings::stay_open},
    {"told_stays", &Settings::told_stays},
    {"reminders", &Settings::reminders},
    {"live_preview", &Settings::live_preview},
    {"format_bar", &Settings::format_bar},
    {"system_title_bar", &Settings::system_title_bar},
    {"backlinks", &Settings::backlinks},
    {"mouse", &Settings::mouse},
    {"start_home", &Settings::start_home},
    {"fresh", &Settings::started_fresh},
};

constexpr Number kNumbers[] = {
    {"zoom", &Settings::zoom, kMinZoom, kMaxZoom},
    {"font_size", &Settings::font_size, 8, 32},
    {"line_width", &Settings::line_width, 480, 1600},
    {"tab_width", &Settings::tab_width, 1, 8},
    {"autosave_ms", &Settings::autosave_ms, 200, 10000},
    {"sidebar_width", &Settings::sidebar_width, 180, 600},
};

const Name kNames[] = {
    {"theme", &Settings::theme},       {"accent", &Settings::accent},
    {"language", &Settings::language}, {"font", &Settings::editor_font},
    {"sort", &Settings::sort},
};

void Apply(Settings& settings, std::string_view key, std::string_view value) {
  for (const auto& flag : kFlags) {
    if (key == flag.key && (value == "on" || value == "off")) {
      settings.*flag.field = value == "on";
    }
  }
  for (const auto& number : kNumbers) {
    if (key != number.key) continue;
    int parsed = 0;
    const auto* end = value.data() + value.size();
    const auto result = std::from_chars(value.data(), end, parsed);
    if (result.ec == std::errc() && result.ptr == end) {
      settings.*number.field = std::clamp(parsed, number.low, number.high);
    }
  }
  for (const auto& name : kNames) {
    if (key == name.key && !value.empty()) settings.*name.field = value;
  }
}

using Lines = std::vector<std::string>;

// The only one that is about the notes, and does not come from other folders.
constexpr std::string_view kFresh = "fresh=";

std::filesystem::path OfFolder(const std::filesystem::path& root) {
  return root / ".mandua" / "settings";
}

// Where one earlier version kept them for all folders.
std::filesystem::path OfUser() {
  return ConfigPath().parent_path() / "settings";
}

bool IsMain(const std::filesystem::path& root) {
  std::error_code ignored;
  return std::filesystem::equivalent(root, NotesFolder(), ignored);
}

bool HasPreferences(const Lines& lines) {
  return std::any_of(lines.begin(), lines.end(), [](const std::string& line) {
    return !line.empty() && !line.starts_with(kFresh);
  });
}

// What a folder starts with: the preferences in use elsewhere.
Lines Inherited() {
  auto lines = ReadLines(OfUser());
  return HasPreferences(lines) ? lines : ReadLines(OfFolder(NotesFolder()));
}

// Whether those of the folder are still to be taken from elsewhere.
bool Inherits(const std::filesystem::path& root, const Lines& own) {
  return !HasPreferences(own) ||
         (IsMain(root) && HasPreferences(ReadLines(OfUser())));
}

void Apply(Settings& settings, const Lines& lines) {
  for (const auto& line : lines) {
    const auto equals = line.find('=');
    if (equals == std::string::npos) continue;
    const std::string_view view = line;
    Apply(settings, view.substr(0, equals), view.substr(equals + 1));
  }
  if (std::find(std::begin(kThemeNames), std::end(kThemeNames),
                settings.theme) == std::end(kThemeNames)) {
    settings.theme = kThemeNames[0];
  }
  settings.sort = NoteOrderOf(settings.sort).key;
  ResolveTheme(settings, /*system_light=*/false);
}

}  // namespace

void ResolveTheme(Settings& settings, bool system_light) {
  settings.light_theme =
      settings.theme == "light" || (settings.theme == "system" && system_light);
}

void ToggleTheme(Settings& settings) {
  settings.light_theme = !settings.light_theme;
  settings.theme = settings.light_theme ? "light" : "dark";
}

Settings LoadSettings(const std::filesystem::path& root) {
  Settings settings;
  const auto own = ReadLines(OfFolder(root));
  if (!Inherits(root, own)) {
    Apply(settings, own);
    return settings;
  }
  Apply(settings, Inherited());
  settings.started_fresh =
      std::find(own.begin(), own.end(), "fresh=on") != own.end();
  return settings;
}

void SaveSettings(const std::filesystem::path& root, const Settings& settings) {
  std::string text;
  for (const auto& flag : kFlags) {
    text += std::string(flag.key) + (settings.*flag.field ? "=on\n" : "=off\n");
  }
  for (const auto& number : kNumbers) {
    text += std::string(number.key) + "=" +
            std::to_string(settings.*number.field) + "\n";
  }
  for (const auto& name : kNames) {
    text += std::string(name.key) + "=" + settings.*name.field + "\n";
  }
  WriteFileAtomically(OfFolder(root), text);
}

void AdoptSettings(const std::filesystem::path& root) {
  if (!Inherits(root, ReadLines(OfFolder(root))) ||
      !HasPreferences(Inherited())) {
    return;
  }
  SaveSettings(root, LoadSettings(root));
  if (IsMain(root)) {
    std::error_code ignored;
    std::filesystem::remove(OfUser(), ignored);
  }
}

}  // namespace mandua
