#include "mandua/notes_folder.h"

#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>

#include "mandua/files.h"
#include "mandua/language.h"
#include "mandua/markdown_store.h"
#include "mandua/places.h"

namespace mandua {
namespace {

constexpr std::string_view kNotes = "notes=";
constexpr std::string_view kExports = "exports=";
constexpr std::string_view kProfile = "exports_for=";

std::string Written(std::string_view name) {
  for (const auto& line : ReadLines(ConfigPath())) {
    if (line.starts_with(name)) return line.substr(name.size());
  }
  return {};
}

std::filesystem::path Remembered(std::string_view name) {
  return PathFromUtf8(Written(name));
}

void Write(std::string_view name, std::string_view value) {
  std::string contents(name);
  contents += value;
  contents += '\n';
  for (const auto& line : ReadLines(ConfigPath())) {
    if (!line.starts_with(name)) contents += line + '\n';
  }
  WriteFileAtomically(ConfigPath(), contents);
}

void Remember(std::string_view name, const std::filesystem::path& folder) {
  auto path = std::filesystem::absolute(folder).lexically_normal();
  // `notes/` would have an empty last part.
  if (!path.has_filename() && path.has_relative_path()) {
    path = path.parent_path();
  }
  const auto text = path.generic_u8string();
  if (text.find(u8'\n') != std::u8string::npos) {
    throw std::invalid_argument(Tr("The name of the folder has a line break"));
  }
  Write(name, std::string(text.begin(), text.end()));
}

// The one for documents, which desktops keep in a file and translate.
std::filesystem::path Documents() {
  constexpr std::string_view name = "XDG_DOCUMENTS_DIR=\"";
  constexpr std::string_view home = "$HOME";
  const Places& places = CurrentPlaces();
  for (const auto& line :
       ReadLines(places.config.parent_path() / "user-dirs.dirs")) {
    if (!line.starts_with(name) || !line.ends_with('"')) continue;
    const auto path = line.substr(name.size(), line.size() - name.size() - 1);
    if (!path.starts_with(home)) return PathFromUtf8(path);
    const auto below = path.find_first_not_of('/', home.size());
    return below == std::string::npos
               ? places.home
               : places.home / PathFromUtf8(path.substr(below));
  }
  return places.home / "Documents";
}

}  // namespace

std::filesystem::path ConfigPath() {
  return CurrentPlaces().config / "config";
}

std::filesystem::path NotesFolder() {
  const auto folder = Remembered(kNotes);
  return folder.empty() ? CurrentPlaces().home / "mandua-notes" : folder;
}

bool IsNotesFolder(const std::filesystem::path& folder) {
  std::error_code ignored;
  return std::filesystem::equivalent(folder, NotesFolder(), ignored);
}

std::size_t LookAtFolder(const std::filesystem::path& folder) {
  std::error_code ignored;
  if (!std::filesystem::is_directory(folder, ignored)) {
    throw std::invalid_argument(
        Tr("There is no folder {0}", ShortPath(folder)));
  }
  const auto whole = std::filesystem::canonical(folder);
  if (whole == whole.root_path() ||
      std::filesystem::equivalent(whole, CurrentPlaces().home, ignored)) {
    throw std::invalid_argument(
        Tr("That one has much more than notes. Choose a folder inside it"));
  }
  return MarkdownStore(whole).List().size();
}

void RememberNotesFolder(const std::filesystem::path& folder) {
  Remember(kNotes, folder);
}

std::filesystem::path ExportFolder() {
  for (const auto& folder : {Remembered(kExports), Documents()}) {
    std::error_code ignored;
    if (std::filesystem::is_directory(folder, ignored)) return folder;
  }
  return CurrentPlaces().home;
}

void RememberExportFolder(const std::filesystem::path& folder) {
  Remember(kExports, folder);
}

std::string ExportProfile() {
  return Written(kProfile);
}

void RememberExportProfile(std::string_view profile) {
  Write(kProfile, profile);
}

}  // namespace mandua
