#include "mandua/settings.h"

#include <algorithm>
#include <charconv>
#include <fstream>
#include <stdexcept>
#include <string_view>

#include "mandua/files.h"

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
    {"light", &Settings::light_theme},
    {"line_numbers", &Settings::line_numbers},
    {"wrap", &Settings::word_wrap},
    {"sidebar", &Settings::sidebar_visible},
    {"autosync", &Settings::auto_sync},
    {"backlinks", &Settings::backlinks},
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
    {"accent", &Settings::accent},
    {"font", &Settings::editor_font},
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

std::vector<std::string> Lines(const std::filesystem::path& path) {
  std::vector<std::string> lines;
  std::ifstream input(path, std::ios::binary);
  std::string line;
  while (std::getline(input, line)) {
    if (line.ends_with('\r')) line.pop_back();
    if (!line.empty()) lines.push_back(std::move(line));
  }
  return lines;
}

}  // namespace

Settings LoadSettings(const std::filesystem::path& root) {
  Settings settings;
  for (const auto& line : Lines(root / ".mandua/settings")) {
    const auto equals = line.find('=');
    if (equals == std::string::npos) continue;
    const std::string_view view = line;
    Apply(settings, view.substr(0, equals), view.substr(equals + 1));
  }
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
  WriteFileAtomically(root / ".mandua/settings", text);
}

std::vector<std::string> LoadSession(const std::filesystem::path& root) {
  return Lines(root / ".mandua/session");
}

void SaveSession(const std::filesystem::path& root,
                 const std::vector<std::string>& ids) {
  std::string text;
  for (const auto& id : ids) text += id + "\n";
  WriteFileAtomically(root / ".mandua/session", text);
}

}  // namespace mandua
