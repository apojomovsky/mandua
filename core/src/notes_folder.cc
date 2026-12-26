#include "mandua/notes_folder.h"

#include <stdexcept>
#include <string>
#include <string_view>

#include "mandua/files.h"
#include "mandua/language.h"
#include "mandua/places.h"

namespace mandua {
namespace {

constexpr std::string_view kNotes = "notes=";

}  // namespace

std::filesystem::path ConfigPath() {
  return CurrentPlaces().config / "config";
}

std::filesystem::path NotesFolder() {
  for (const auto& line : ReadLines(ConfigPath())) {
    if (line.starts_with(kNotes) && line.size() > kNotes.size()) {
      return PathFromUtf8(std::string_view(line).substr(kNotes.size()));
    }
  }
  return CurrentPlaces().home / "mandua-notes";
}

void RememberNotesFolder(const std::filesystem::path& folder) {
  auto path = std::filesystem::absolute(folder).lexically_normal();
  // `notes/` would have an empty last part.
  if (!path.has_filename() && path.has_relative_path()) {
    path = path.parent_path();
  }
  const auto text = path.generic_u8string();
  if (text.find(u8'\n') != std::u8string::npos) {
    throw std::invalid_argument(Tr("The name of the folder has a line break"));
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
