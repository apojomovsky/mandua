#include "mandua/workspace.h"

#include <algorithm>
#include <iterator>
#include <set>
#include <stdexcept>
#include <utility>

#include "mandua/files.h"
#include "mandua/language.h"
#include "mandua/recent_notes.h"
#include "mandua/search_index.h"
#include "mandua/text.h"
#include "mandua/wiki_links.h"

namespace mandua {
namespace {

char Lower(char c) {
  return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
}

std::string Lowercase(std::string_view text) {
  std::string result(text);
  std::transform(result.begin(), result.end(), result.begin(), Lower);
  return result;
}

std::string_view Trim(std::string_view text) {
  const auto first = text.find_first_not_of(" \t\r\n");
  if (first == std::string_view::npos) return {};
  return text.substr(first, text.find_last_not_of(" \t\r\n") - first + 1);
}

// Orders identifiers as a file tree: at each level folders precede notes.
bool TreeOrder(std::string_view left, std::string_view right) {
  while (true) {
    const auto left_end = left.find('/');
    const auto right_end = right.find('/');
    const bool left_folder = left_end != std::string_view::npos;
    const bool right_folder = right_end != std::string_view::npos;
    if (left_folder != right_folder) return left_folder;
    const auto left_part = left.substr(0, left_end);
    const auto right_part = right.substr(0, right_end);
    if (left_part != right_part) {
      // As people read them; the bytes decide between names that read the same.
      const auto left_letters = FoldLetters(left_part).letters;
      const auto right_letters = FoldLetters(right_part).letters;
      if (left_letters != right_letters) return left_letters < right_letters;
      return left_part < right_part;
    }
    if (!left_folder) return false;
    left.remove_prefix(left_end + 1);
    right.remove_prefix(right_end + 1);
  }
}

std::string TrimParts(std::string_view name) {
  std::string id;
  while (true) {
    const auto end = name.find('/');
    const auto part = Trim(name.substr(0, end));
    if (part.empty()) throw std::invalid_argument(Tr("The name is incomplete"));
    id += part;
    if (end == std::string_view::npos) return id;
    id += '/';
    name.remove_prefix(end + 1);
  }
}

// How a new note begins.
std::string Heading(std::string_view id) {
  return "# " + std::string(id.substr(id.find_last_of('/') + 1)) + "\n\n";
}

constexpr const char* kTrashed = ".mandua/trashed";
// What can be put back; the rest stays in the trash.
constexpr std::size_t kRestorable = 50;

// A path that nothing has, numbered if it needs to be; without its extension.
std::string FreePlace(const std::filesystem::path& folder,
                      const std::string& name, std::string_view extension) {
  std::string place = name;
  for (int n = 2; std::filesystem::exists(std::filesystem::symlink_status(
           folder / PathFromUtf8(place + std::string(extension))));
       ++n) {
    place = name + "-" + std::to_string(n);
  }
  return place;
}

// The latest first. Losing this loses no note, so failing is not an error.
void WriteTrashed(const std::filesystem::path& root,
                  const std::vector<std::string>& lines) {
  std::string contents;
  for (std::size_t i = 0; i < std::min(lines.size(), kRestorable); ++i) {
    contents += lines[i] + '\n';
  }
  try {
    WriteFileAtomically(root / kTrashed, contents);
  } catch (const std::exception&) {
    return;
  }
}

}  // namespace

Workspace::Workspace(const std::filesystem::path& root)
    : root_(root), store_(root) {}

Workspace::~Workspace() = default;

std::vector<std::string> Workspace::Notes(std::string_view query) {
  const auto needle = Lowercase(Trim(query));
  if (needle.empty()) {
    auto result = store_.List();
    std::sort(result.begin(), result.end(), TreeOrder);
    return result;
  }
  RefreshIndex();
  std::set<std::string> matches;
  for (auto& id : index_->Search(needle)) matches.insert(std::move(id));
  std::vector<std::string> result;
  std::copy_if(ids_.begin(), ids_.end(), std::back_inserter(result),
               [&](const std::string& id) {
                 return matches.count(id) != 0 ||
                        Lowercase(id).find(needle) != std::string::npos;
               });
  return result;
}

std::vector<TextMatch> Workspace::FindText(
    std::string_view query, std::size_t limit,
    const std::function<bool(const std::string&)>& skip) {
  RefreshIndex();
  return index_->Find(query, limit, skip);
}

std::vector<std::string> Workspace::Tree() const {
  auto result = store_.List();
  for (const auto& folder : store_.EmptyFolders()) {
    result.push_back(folder + "/");
  }
  // Those have a place of their own.
  std::erase_if(result, IsTaskList);
  std::sort(result.begin(), result.end(), TreeOrder);
  return result;
}

// Folders are not indexed or synchronized, so nothing is announced.
std::string Workspace::CreateFolder(std::string_view name) {
  auto path = TrimParts(name);
  const std::lock_guard lock(FilesMutex());
  store_.CreateFolder(path);
  return path;
}

void Workspace::RemoveFolder(std::string_view path) {
  const std::lock_guard lock(FilesMutex());
  store_.RemoveFolder(path);
}

void Workspace::RefreshIndex() {
  if (!index_) {
    index_ = std::make_unique<SearchIndex>(root_ / ".mandua/index.sqlite");
  }
  // The listing is reused while the user types, as long as the index is.
  if (index_stale_) {
    stamps_ = index_->Refresh(store_);
    ids_.clear();
    for (const auto& stamp : stamps_) ids_.push_back(stamp.id);
    std::sort(ids_.begin(), ids_.end(), TreeOrder);
    index_stale_ = false;
  }
}

std::string Workspace::OpenLink(std::string_view from,
                                std::string_view target) {
  if (auto found = LinkResolver(store_.List()).Resolve(from, target)) {
    return *found;
  }
  return Create(NewLinkedNote(from, target));
}

std::vector<Backlink> Workspace::Backlinks(std::string_view id) {
  RefreshIndex();
  const LinkResolver notes(ids_);
  std::vector<Backlink> result;
  for (auto& link : index_->Links()) {
    if (link.source == id || notes.Resolve(link.source, link.target) != id) {
      continue;
    }
    // One entry for a line, however often it links.
    if (!result.empty() && result.back().id == link.source &&
        result.back().line == link.line) {
      continue;
    }
    result.push_back({std::move(link.source), link.line, std::move(link.text)});
  }
  return result;
}

Agenda Workspace::DueTasks(Day today, int ahead) {
  RefreshIndex();
  return MakeAgenda(index_->Tasks(AddDays(today, ahead)), today, ahead);
}

std::optional<std::pair<std::string, std::string>> Workspace::EditTask(
    std::string_view id, std::size_t line, std::string_view text,
    const TaskChange& change, Day today) {
  std::optional<std::pair<std::string, std::string>> changed;
  {
    const std::lock_guard lock(FilesMutex());
    const auto contents = store_.Read(id);
    if (!contents) return std::nullopt;
    const auto edit = ChangeTask(*contents, line, text, change, today);
    if (!edit) return std::nullopt;
    changed.emplace(*contents, *contents);
    changed->second.replace(edit->begin, edit->end - edit->begin, edit->text);
    store_.Save(id, changed->second);
  }
  Announce();
  return changed;
}

std::string Workspace::AddTask(std::string_view id, std::string_view text,
                               const Moment& now, bool dated) {
  const auto name = TrimParts(id);
  std::string line;
  {
    const std::lock_guard lock(FilesMutex());
    const auto contents = store_.Read(name);
    const auto added =
        mandua::AddTask(contents.value_or(Heading(name)), text, now, dated);
    if (!added) throw std::invalid_argument(Tr("The task has no text"));
    store_.Save(name, *added);
    const auto last = Trim(*added);
    line = last.substr(last.rfind('\n') + 1);
  }
  Announce();
  return line;
}

std::vector<DueTask> Workspace::Tasks() {
  RefreshIndex();
  return index_->Tasks();
}

std::vector<std::string> Workspace::TaskLists() {
  RefreshIndex();
  std::vector<std::string> lists;
  std::copy_if(ids_.begin(), ids_.end(), std::back_inserter(lists),
               [](const std::string& id) {
                 return id != kInbox && IsTaskList(id);
               });
  return lists;
}

std::string Workspace::CreateTaskList(std::string_view name) {
  return Create(std::string(kInbox) + "/" + std::string(name));
}

std::optional<std::vector<Rewrite>> Workspace::MoveTask(std::string_view id,
                                                        std::size_t line,
                                                        std::string_view text,
                                                        std::string_view to) {
  const auto name = TrimParts(to);
  if (name == id) return std::nullopt;
  std::vector<Rewrite> written;
  {
    const std::lock_guard lock(FilesMutex());
    const auto from = store_.Read(id);
    if (!from) return std::nullopt;
    const auto there = store_.Read(name).value_or(Heading(name));
    auto moved = mandua::MoveTask(*from, line, text, there);
    if (!moved) return std::nullopt;
    written = {{name, there, std::move(moved->to)},
               {std::string(id), *from, std::move(moved->from)}};
    for (const auto& one : written) store_.Save(one.id, one.after);
  }
  Announce();
  return written;
}

bool Workspace::TakeBack(const std::vector<Rewrite>& rewrites) {
  {
    const std::lock_guard lock(FilesMutex());
    for (const auto& one : rewrites) {
      if (store_.Read(one.id) != one.after) return false;
    }
    for (auto one = rewrites.rbegin(); one != rewrites.rend(); ++one) {
      store_.Save(one->id, one->before);
    }
  }
  Announce();
  return true;
}

std::vector<NoteStamp> Workspace::LastChanged(std::size_t limit) {
  RefreshIndex();
  auto stamps = stamps_;
  std::erase_if(stamps, [](const NoteStamp& one) {
    return IsTaskList(one.id);
  });
  const auto end = stamps.begin() +
                   static_cast<std::ptrdiff_t>(std::min(limit, stamps.size()));
  std::partial_sort(stamps.begin(), end, stamps.end(),
                    [](const NoteStamp& one, const NoteStamp& other) {
                      if (one.modified != other.modified) {
                        return one.modified > other.modified;
                      }
                      return one.id < other.id;
                    });
  stamps.erase(end, stamps.end());
  return stamps;
}

std::vector<OutgoingLink> Workspace::Links(std::string_view id) const {
  const auto contents = store_.Read(id);
  if (!contents) return {};
  const LinkResolver notes(store_.List());
  std::vector<OutgoingLink> result;
  for (auto& link : FindWikiLinks(*contents)) {
    auto found = notes.Resolve(id, link.target);
    result.push_back({std::move(link.target), std::move(found)});
  }
  return result;
}

std::vector<std::string> Workspace::LinkNames(std::string_view from) const {
  const auto ids = store_.List();
  const LinkResolver notes(ids);
  std::vector<std::string> names;
  for (const auto& id : ids) {
    if (id != from) names.push_back(notes.NameFor(id, from));
  }
  std::sort(names.begin(), names.end());
  return names;
}

std::optional<std::string> Workspace::Read(std::string_view id) const {
  return store_.Read(id);
}

std::string Workspace::Create(std::string_view name) {
  const auto id = TrimParts(name);
  if (store_.Read(id)) {
    throw std::invalid_argument(Tr("A note named {0} already exists", id));
  }
  {
    const std::lock_guard lock(FilesMutex());
    store_.Save(id, Heading(id));
  }
  Announce();
  return id;
}

SaveResult Workspace::Save(std::string_view id, std::string_view original,
                           std::string_view edited) {
  SaveResult result{std::string(id), false};
  {
    const std::lock_guard lock(FilesMutex());
    const auto current = store_.Read(id);
    if (current && *current != original && *current != edited) {
      result = {std::string(id) + "-conflict", true};
      for (int n = 2; store_.Read(result.id); ++n) {
        result.id = std::string(id) + "-conflict-" + std::to_string(n);
      }
    }
    store_.Save(result.id, edited);
  }
  Announce();
  return result;
}

Attachment Workspace::Attach(std::string_view id, std::string_view name,
                             std::string_view bytes) {
  auto attachment = SaveAttachment(root_, id, name, bytes);
  Announce();
  return attachment;
}

void Workspace::Announce() {
  InvalidateIndex();
  if (changed_) changed_();
}

// Brings links up to date after files moved. Returns the notes that changed
// without having moved.
std::vector<std::string> Workspace::Relink(const std::vector<std::string>& ids,
                                           const Renames& renames) {
  const LinkResolver before(ids);
  const LinkResolver after(store_.List());
  std::vector<std::string> relinked;
  for (const auto& id : ids) {
    const std::string now = renames(id);
    const auto contents = store_.Read(now);
    if (!contents) continue;
    const auto edited = Retarget(RelinkAttachments(*contents, id, now), id,
                                 before, after, renames);
    if (edited == *contents) continue;
    store_.Save(now, edited);
    if (now == id) relinked.push_back(id);
  }
  return relinked;
}

std::string Workspace::Rename(std::string_view id, std::string_view name,
                              std::vector<std::string>* relinked) {
  if (!store_.Read(id)) {
    throw std::invalid_argument(Tr("Note not found: {0}", id));
  }
  auto renamed = TrimParts(name);
  if (renamed != id) {
    {
      const std::lock_guard lock(FilesMutex());
      const auto before = store_.List();
      store_.Rename(id, renamed);
      const auto renames = [&](const std::string& note) {
        return note == id ? renamed : note;
      };
      auto changed = Relink(before, renames);
      RenameRecentNotes(root_, renames);
      if (relinked != nullptr) *relinked = std::move(changed);
    }
    Announce();
  }
  return renamed;
}

std::filesystem::path Workspace::MovableFolder(std::string_view path) const {
  auto folder = store_.FolderPath(path);
  if (path == "assets") {
    throw std::invalid_argument(Tr("The assets folder holds the attachments"));
  }
  if (!std::filesystem::exists(folder)) {
    throw std::invalid_argument(Tr("Folder not found: {0}", path));
  }
  return folder;
}

FolderMove Workspace::RenameFolder(std::string_view path,
                                   std::string_view name) {
  const auto source = MovableFolder(path);
  FolderMove move{TrimParts(name), {}, {}};
  if (move.path == path) return move;
  const std::string inside = std::string(path) + "/";
  if (move.path.starts_with(inside)) {
    throw std::invalid_argument(Tr("A folder cannot go inside itself"));
  }
  const auto destination = store_.FolderPath(move.path);
  if (move.path == "assets" || std::filesystem::exists(destination)) {
    throw std::invalid_argument(
        Tr("A folder named {0} already exists", move.path));
  }
  {
    const std::lock_guard lock(FilesMutex());
    const auto before = store_.List();
    std::filesystem::create_directories(destination.parent_path());
    std::filesystem::rename(source, destination);
    const auto renames = [&](const std::string& note) {
      return note.starts_with(inside)
                 ? move.path + note.substr(inside.size() - 1)
                 : note;
    };
    move.relinked = Relink(before, renames);
    RenameRecentNotes(root_, renames);
    for (const auto& note : before) {
      if (note.starts_with(inside))
        move.notes.emplace_back(note, renames(note));
    }
  }
  Announce();
  return move;
}

// Moves a note or folder to a free place in the trash, numbered if the name was
// trashed before, and notes where it was.
void Workspace::MoveToTrash(std::string_view path,
                            std::string_view extension) const {
  const std::string name(path);
  const std::string end(extension);
  const std::lock_guard lock(FilesMutex());
  const std::string place = FreePlace(root_ / ".trash", name, end);
  const auto destination = root_ / ".trash" / PathFromUtf8(place + end);
  std::filesystem::create_directories(destination.parent_path());
  std::filesystem::rename(root_ / PathFromUtf8(name + end), destination);
  auto trashed = ReadLines(root_ / kTrashed);
  trashed.insert(trashed.begin(),
                 place + end + '\t' + name + (end.empty() ? "/" : end));
  WriteTrashed(root_, trashed);
}

std::optional<Restored> Workspace::RestoreLast() {
  std::optional<Restored> restored;
  {
    const std::lock_guard lock(FilesMutex());
    auto trashed = ReadLines(root_ / kTrashed);
    const auto before = trashed.size();
    while (!restored && !trashed.empty()) {
      restored = Restore(trashed.front());
      trashed.erase(trashed.begin());
    }
    if (trashed.size() != before) WriteTrashed(root_, trashed);
  }
  if (restored) Announce();
  return restored;
}

// Puts back what a line of the record tells, if it is still there.
std::optional<Restored> Workspace::Restore(std::string_view line) const {
  const auto tab = line.find('\t');
  if (tab == std::string_view::npos) return std::nullopt;
  const auto place = line.substr(0, tab);
  auto path = line.substr(tab + 1);
  const bool folder = path.ends_with('/');
  const std::string_view end = folder ? "" : ".md";
  if (!folder && !path.ends_with(end)) return std::nullopt;
  path.remove_suffix(folder ? 1 : end.size());
  if (!IsSafeRelativePath(place) || !IsSafeRelativePath(path)) {
    return std::nullopt;
  }
  const auto source = root_ / ".trash" / PathFromUtf8(place);
  const auto status = std::filesystem::symlink_status(source);
  if (folder ? !std::filesystem::is_directory(status)
             : !std::filesystem::is_regular_file(status)) {
    return std::nullopt;
  }
  Restored restored{FreePlace(root_, std::string(path), end), folder};
  // Refuses to go through links to elsewhere.
  const auto destination = folder ? store_.FolderPath(restored.path)
                                  : root_ / PathFromUtf8(restored.path + ".md");
  if (!folder) static_cast<void>(store_.Read(restored.path));
  std::filesystem::create_directories(destination.parent_path());
  std::filesystem::rename(source, destination);
  return restored;
}

std::string Workspace::Duplicate(std::string_view id) {
  const auto contents = store_.Read(id);
  if (!contents) {
    throw std::invalid_argument(Tr("Note not found: {0}", id));
  }
  const auto base = Tr("{0} copy", id);
  auto name = base;
  for (int n = 2; store_.Read(name); ++n) {
    name = base + " " + std::to_string(n);
  }
  const auto copy = Create(name);
  Save(copy, *store_.Read(copy), *contents);
  return copy;
}

Copied Workspace::SaveCopy(const std::filesystem::path& file) const {
  return mandua::SaveCopy(root_, file);
}

BroughtBack Workspace::BringBackCopy(const std::filesystem::path& file) {
  const auto brought = mandua::BringBackCopy(root_, file);
  InvalidateIndex();
  if (brought.notes + brought.others > 0) Announce();
  return brought;
}

bool Workspace::Trash(std::string_view id) {
  if (!store_.Read(id)) return false;
  MoveToTrash(id, ".md");
  Announce();
  return true;
}

void Workspace::TrashFolder(std::string_view path) {
  // Says what is wrong with it.
  static_cast<void>(MovableFolder(path));
  MoveToTrash(path, "");
  Announce();
}

}  // namespace mandua
