#include "mandua/recent_notes.h"

#include <algorithm>
#include <fstream>
#include <system_error>

#include "mandua/files.h"

namespace mandua {
namespace {

constexpr std::size_t kKept = 50;
// Shown for less, a note was only passed by.
constexpr auto kLongEnough = std::chrono::seconds(1);

std::filesystem::path File(const std::filesystem::path& root) {
  return root / ".mandua/recent";
}

// Without waiting for the disk, as losing it does no harm.
void Write(const std::filesystem::path& root,
           const std::vector<std::string>& ids) {
  std::error_code ignored;
  try {
    CreateFolders(root / ".mandua");
  } catch (const WriteError&) {
    return;
  }
  const auto draft = root / ".mandua/recent.new";
  {
    std::ofstream output(draft, std::ios::binary | std::ios::trunc);
    for (const auto& id : ids) output << id << '\n';
    if (!output.flush()) return;
  }
  std::filesystem::rename(draft, File(root), ignored);
}

}  // namespace

std::vector<std::string> RecentNotes(const std::filesystem::path& root) {
  try {
    return ReadLines(File(root));
  } catch (const std::exception&) {
    return {};
  }
}

void RememberNote(const std::filesystem::path& root, std::string_view id) {
  if (id.empty() || id.find('\n') != std::string_view::npos) return;
  auto ids = RecentNotes(root);
  if (!ids.empty() && ids.front() == id) return;
  std::erase(ids, id);
  ids.insert(ids.begin(), std::string(id));
  ids.resize(std::min(ids.size(), kKept));
  Write(root, ids);
}

void RenameRecentNotes(
    const std::filesystem::path& root,
    const std::function<std::string(const std::string&)>& renames) {
  const auto before = RecentNotes(root);
  auto ids = before;
  for (auto& id : ids) id = renames(id);
  if (ids != before) Write(root, ids);
}

NoteVisits::~NoteVisits() {
  Show("");
}

void NoteVisits::Show(const std::string& id, Clock::time_point now) {
  if (id == shown_) return;
  if (now - since_ >= kLongEnough) Keep();
  shown_ = id;
  since_ = now;
}

void NoteVisits::Keep() {
  RememberNote(root_, shown_);
}

}  // namespace mandua
