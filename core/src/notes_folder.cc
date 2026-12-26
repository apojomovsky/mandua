#include "mandua/notes_folder.h"

#include <cstdlib>
#include <stdexcept>
#include <string>
#include <string_view>

#include "mandua/files.h"

namespace mandua {
namespace {

constexpr std::string_view kNotes = "notes=";

std::filesystem::path FromEnvironment(const char* name) {
  const char* value = std::getenv(name);
  return value == nullptr ? std::filesystem::path() : value;
}

}  // namespace

std::filesystem::path ConfigPath() {
  const auto base = FromEnvironment("XDG_CONFIG_HOME");
  return (base.is_absolute() ? base : FromEnvironment("HOME") / ".config") /
         "mandua" / "config";
}

std::filesystem::path StateDirectory() {
  const auto base = FromEnvironment("XDG_STATE_HOME");
  return (base.is_absolute() ? base
                             : FromEnvironment("HOME") / ".local" / "state") /
         "mandua";
}

std::filesystem::path NotesFolder() {
  for (const auto& line : ReadLines(ConfigPath())) {
    if (line.starts_with(kNotes) && line.size() > kNotes.size()) {
      return PathFromUtf8(std::string_view(line).substr(kNotes.size()));
    }
  }
  return FromEnvironment("HOME") / "mandua-notes";
}

void RememberNotesFolder(const std::filesystem::path& folder) {
  auto path = std::filesystem::absolute(folder).lexically_normal();
  // `notes/` would have an empty last part.
  if (!path.has_filename() && path.has_relative_path()) {
    path = path.parent_path();
  }
  const auto text = path.generic_u8string();
  if (text.find(u8'\n') != std::u8string::npos) {
    throw std::invalid_argument("The name of the folder has a line break");
  }
  std::string contents(kNotes);
  contents.append(text.begin(), text.end());
  contents += '\n';
  for (const auto& line : ReadLines(ConfigPath())) {
    if (!line.starts_with(kNotes)) contents += line + '\n';
  }
  WriteFileAtomically(ConfigPath(), contents);
}

}  // namespace mandua
