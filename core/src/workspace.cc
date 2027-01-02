#include "mandua/workspace.h"

#include <algorithm>
#include <iterator>
#include <map>
#include <set>
#include <stdexcept>
#include <unordered_set>
#include <utility>

#include "mandua/files.h"
#include "mandua/language.h"
#include "mandua/markdown.h"
#include "mandua/note_names.h"
#include "mandua/note_order.h"
#include "mandua/note_versions.h"
#include "mandua/recent_notes.h"
#include "mandua/search_index.h"
#include "mandua/text.h"
#include "mandua/trash_period.h"
#include "mandua/wiki_links.h"

namespace mandua {
namespace {

std::string_view Trim(std::string_view text) {
  const auto first = text.find_first_not_of(" \t\r\n");
  if (first == std::string_view::npos) return {};
  return text.substr(first, text.find_last_not_of(" \t\r\n") - first + 1);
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

std::string_view BareName(std::string_view id) {
  return id.substr(id.find_last_of('/') + 1);
}

// How a new note begins.
std::string Heading(std::string_view id) {
  return "# " + std::string(BareName(id)) + "\n\n";
}

// Where notes are until they have a name, below the folder of notes, and what
// they are called there, in a folder as the one that they go to.
constexpr std::string_view kUnnamed = ".mandua/new";
constexpr std::string_view kNew = "new";

// Changes a title at the beginning that is the name that the note had.
std::string Retitle(std::string text, std::string_view from,
                    std::string_view to) {
  const auto start = text.find_first_not_of(" \t\r\n");
  if (start == std::string::npos) return text;
  const auto line =
      std::string_view(text).substr(start, text.find('\n', start) - start);
  if (!line.starts_with("# ") || Trim(line.substr(2)) != BareName(from)) {
    return text;
  }
  text.replace(text.find(BareName(from), start), BareName(from).size(),
               BareName(to));
  return text;
}

// Tells what a part says now, for somebody to choose.
void Conflict(const DetailChange& change, DetailOutcome& outcome) {
  using Part = DetailChange::Kind;
  outcome.kind = DetailOutcome::Kind::kConflict;
  outcome.change = change;
  const TaskDetails& task = outcome.task;
  switch (change.kind) {
    case Part::kText:
      outcome.other = task.text;
      break;
    case Part::kNote:
      outcome.other = task.note;
      break;
    case Part::kStep:
      if (change.step < task.steps.size()) {
        outcome.other = task.steps[change.step].text;
      }
      break;
    case Part::kTick:
      // It is enough to see how it is now.
      outcome.kind = DetailOutcome::Kind::kWritten;
      break;
  }
}

}  // namespace

Workspace::Workspace(const std::filesystem::path& root)
    : root_(root), store_(root) {}

Workspace::~Workspace() = default;

std::vector<std::string> Workspace::Notes(std::string_view query) {
  if (Trim(query).empty()) {
    auto result = store_.List();
    SortNotes(result, NoteOrder::kName);
    return result;
  }
  RefreshIndex();
  auto result = ids_;
  bool looked = false;
  for (std::size_t at = 0; at < query.size();) {
    const auto end = std::min(query.find_first_of(" \t\r\n", at), query.size());
    const auto word = query.substr(at, end - at);
    at = end + 1;
    // Punctuation alone is not in the index.
    if (CountWords(word) == 0) continue;
    looked = true;
    std::unordered_set<std::string> matches;
    for (auto& id : index_->Search(word)) matches.insert(std::move(id));
    const auto letters = FoldLetters(word).letters;
    std::erase_if(result, [&](const std::string& id) {
      return !matches.contains(id) &&
             FoldLetters(id).letters.find(letters) == std::u32string::npos;
    });
  }
  if (!looked) result.clear();
  return result;
}

std::vector<TextMatch> Workspace::FindText(
    std::string_view query, std::size_t limit,
    const std::function<bool(const std::string&)>& skip) {
  RefreshIndex();
  return index_->Find(query, limit, skip);
}

void Workspace::ReadIndexed(
    const std::vector<std::string>& ids,
    const std::function<void(std::size_t, const std::string&)>& use) {
  RefreshIndex();
  index_->Read(ids, use);
}

std::vector<std::string> Workspace::Tree() const {
  auto result = store_.List();
  for (const auto& folder : store_.EmptyFolders()) {
    result.push_back(folder + "/");
  }
  // Those have a place of their own.
  std::erase_if(result, IsTaskList);
  SortNotes(result, NoteOrder::kName);
  return result;
}

ListedNotes Workspace::Listed(std::string_view query, NoteOrder order) {
  ListedNotes listed;
  const bool all = query.empty();
  const bool dated = order == NoteOrder::kNewest || order == NoteOrder::kOldest;
  if (!all || !dated) listed.ids = all ? Tree() : Notes(query);
  if (dated) {
    // One look at the disk gives the notes and their dates.
    for (auto& stamp : store_.Stamps()) {
      if (all && IsTaskList(stamp.id)) continue;
      if (all) listed.ids.push_back(stamp.id);
      listed.dates.emplace(std::move(stamp.id), stamp.modified);
    }
    if (all) {
      for (const auto& folder : store_.EmptyFolders()) {
        listed.ids.push_back(folder + "/");
      }
    }
    DateFolders(listed.dates);
  }
  if (!all) {
    SortWithoutFolders(listed.ids, order, listed.dates);
  } else if (order != NoteOrder::kName) {
    SortNotes(listed.ids, order, listed.dates);
  }
  return listed;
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
    auto stamps = index_->Refresh(store_);
    // Ordering many names takes longer than seeing that they are the same.
    const bool same =
        std::equal(stamps.begin(), stamps.end(), stamps_.begin(), stamps_.end(),
                   [](const auto& one, const auto& other) {
                     return one.id == other.id;
                   });
    stamps_ = std::move(stamps);
    if (!same) {
      ids_.clear();
      for (const auto& stamp : stamps_) ids_.push_back(stamp.id);
      SortNotes(ids_, NoteOrder::kName);
    }
    index_stale_ = false;
  }
}

LinkedNote Workspace::OpenLink(std::string_view from, std::string_view target) {
  const LinkResolver notes(store_.List());
  if (const auto found = notes.Resolve(from, target)) {
    const auto heading = notes.Heading(from, target);
    if (heading.empty()) return {*found, {}};
    return {*found, markdown::FindHeading(Read(*found).value_or(""), heading)};
  }
  return {Create(NewLinkedNote(from, target)), {}, /*created=*/true};
}

bool Workspace::TakeBackLinked(std::string_view id) {
  {
    const std::lock_guard lock(FilesMutex());
    if (store_.Read(id) != Heading(id)) return false;
    MoveToTrash(root_, std::string(id) + ".md");
  }
  Announce();
  return true;
}

std::set<std::string> Workspace::MissingLinks(std::string_view from,
                                              std::string_view source) const {
  const auto links = FindWikiLinks(source);
  // Most notes have none, and listing all of them takes a while.
  if (links.empty()) return {};
  const LinkResolver notes(store_.List());
  std::set<std::string> missing;
  for (const auto& link : links) {
    if (!notes.Resolve(from, link.target)) missing.insert(link.target);
  }
  return missing;
}

std::optional<LinkedNote> Workspace::FollowLink(std::string_view from,
                                                std::string_view target) const {
  std::string id(from);
  if (!target.starts_with('#')) {
    const auto path = markdown::LinkedPath(from, target);
    if (!path) return std::nullopt;
    id = *path;
    if (id.ends_with(".md")) id.resize(id.size() - 3);
  }
  const auto contents = Read(id);
  if (!contents) return std::nullopt;
  return LinkedNote{
      id, markdown::FindHeading(*contents, markdown::LinkedHeading(target))};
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

std::pair<DetailOutcome, Rewrite> Workspace::ChangeDetails(
    std::string_view id, const TaskDetails& seen, const DetailChange& change,
    Day today) {
  using Kind = DetailOutcome::Kind;
  std::pair<DetailOutcome, Rewrite> result;
  auto& [outcome, written] = result;
  {
    const std::lock_guard lock(FilesMutex());
    const auto contents = store_.Read(id);
    if (!contents) return result;
    auto now = FindAgain(*contents, seen);
    if (!now) return result;
    outcome.task = std::move(*now);
    const auto again = Reapply(seen, outcome.task, change);
    const auto found =
        again ? mandua::ChangeDetails(*contents, outcome.task, *again, today)
              : std::nullopt;
    if (!found) {
      Conflict(change, outcome);
      return result;
    }
    const auto& edit = found->edit;
    written = {std::string(id), *contents, *contents};
    written.after.replace(edit.begin, edit.end - edit.begin, edit.text);
    now = FindDetails(written.after, found->task);
    if (!now) return result;
    outcome.task = std::move(*now);
    outcome.kind = Kind::kWritten;
    if (written.after == written.before) return result;
    store_.Save(id, written.after);
  }
  Announce();
  return result;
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

std::optional<DeletedTask> Workspace::DeleteTask(std::string_view id,
                                                 std::size_t line,
                                                 std::string_view text) {
  std::optional<DeletedTask> deleted;
  {
    const std::lock_guard lock(FilesMutex());
    const auto from = store_.Read(id);
    if (!from) return std::nullopt;
    auto taken = TakeTask(*from, line, text);
    if (!taken) return std::nullopt;
    deleted = {{std::string(id), *from, std::move(taken->left)},
               std::move(taken->lines)};
    store_.Save(id, deleted->note.after);
  }
  Announce();
  return deleted;
}

void Workspace::RestoreTask(const DeletedTask& task) {
  if (TakeBack({task.note})) return;
  {
    const std::lock_guard lock(FilesMutex());
    const auto& id = task.note.id;
    const auto there = store_.Read(id).value_or(Heading(id));
    const std::string first = task.lines.substr(0, task.lines.find('\n'));
    const auto moved = mandua::MoveTask(task.lines, 1, first, there);
    if (!moved) return;
    store_.Save(id, moved->to);
  }
  Announce();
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

std::optional<std::string> Workspace::SaveNew(std::string_view folder,
                                              std::string_view text,
                                              Naming naming) {
  std::string id(folder);
  if (!id.empty()) id += '/';
  id += kNew;
  {
    const std::lock_guard lock(FilesMutex());
    const MarkdownStore unnamed(root_ / kUnnamed);
    if (Trim(text).empty()) {
      unnamed.Remove(id);
      return std::nullopt;
    }
    unnamed.Save(id, text);
    if (naming == Naming::kWhenFinished && !NameFromText(text).finished) {
      return std::nullopt;
    }
    id = PlaceNew(unnamed, id);
  }
  Announce();
  return id;
}

std::vector<std::string> Workspace::NameLeftNew() {
  std::vector<std::string> named;
  if (!std::filesystem::exists(root_ / kUnnamed)) return named;
  {
    const std::lock_guard lock(FilesMutex());
    const MarkdownStore unnamed(root_ / kUnnamed);
    for (const auto& id : unnamed.List()) {
      named.push_back(PlaceNew(unnamed, id));
    }
  }
  if (!named.empty()) Announce();
  return named;
}

// Moves a note to those that have a name. The caller holds FilesMutex().
std::string Workspace::PlaceNew(const MarkdownStore& unnamed,
                                const std::string& id) {
  const auto folder = id.substr(0, id.size() - BareName(id).size());
  auto name = NameFromText(unnamed.Read(id).value_or("")).name;
  if (name.empty()) name = Tr("New Note");
  std::set<std::string> taken{FoldCase(kInbox)};
  for (const auto& note : store_.List()) taken.insert(FoldCase(note));
  const auto first = folder + name;
  auto place = first;
  for (int n = 2; taken.contains(FoldCase(place)); ++n) {
    place = first + " " + std::to_string(n);
  }
  // Also refuses a folder that is a link.
  if (store_.Read(place)) {
    throw std::runtime_error(Tr("A note named {0} already exists", place));
  }
  const auto destination = root_ / PathFromUtf8(place + ".md");
  CreateFolders(destination.parent_path());
  // In one step: at no moment is it in neither place, nor in both.
  std::filesystem::rename(root_ / kUnnamed / PathFromUtf8(id + ".md"),
                          destination);
  return place;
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
    store_.Correct(now, edited);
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
      const auto text = store_.Read(renamed).value_or("");
      if (auto titled = Retitle(text, id, renamed); titled != text) {
        store_.Save(renamed, titled);
      }
      RenameRecentNotes(root_, renames);
      if (relinked != nullptr) *relinked = std::move(changed);
    }
    Announce();
  }
  return renamed;
}

std::vector<std::string> Workspace::Relocate(const Moves& moves) {
  if (moves.empty()) return {};
  std::vector<std::string> relinked;
  {
    const std::lock_guard lock(FilesMutex());
    const auto before = store_.List();
    std::set<std::string> taken;
    for (const auto& [from, to] : moves) {
      if (!store_.Read(from)) {
        throw std::invalid_argument(Tr("Note not found: {0}", from));
      }
      if (store_.Read(to) || !taken.insert(to).second) {
        throw std::invalid_argument(Tr("A note named {0} already exists", to));
      }
    }
    std::size_t done = 0;
    try {
      for (; done < moves.size(); ++done) {
        store_.Rename(moves[done].first, moves[done].second);
      }
    } catch (const std::exception&) {
      // All of them or none.
      while (done > 0) {
        --done;
        store_.Rename(moves[done].second, moves[done].first);
      }
      throw;
    }
    const std::map<std::string, std::string> places(moves.begin(), moves.end());
    const auto renames = [&](const std::string& note) {
      const auto at = places.find(note);
      return at == places.end() ? note : at->second;
    };
    relinked = Relink(before, renames);
    RenameRecentNotes(root_, renames);
  }
  Announce();
  return relinked;
}

FolderMove Workspace::MoveNotes(const std::vector<std::string>& ids,
                                std::string_view folder) {
  FolderMove move;
  if (!folder.empty()) move.path = TrimParts(folder);
  for (const auto& id : ids) {
    const std::string name(BareName(id));
    auto to = move.path.empty() ? name : move.path + "/" + name;
    if (to != id) move.notes.emplace_back(id, std::move(to));
  }
  move.relinked = Relocate(move.notes);
  return move;
}

FolderMove Workspace::MoveBack(const FolderMove& move) {
  FolderMove back;
  for (const auto& [from, to] : move.notes) back.notes.emplace_back(to, from);
  back.relinked = Relocate(back.notes);
  return back;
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
    CreateFolders(destination.parent_path());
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

std::vector<Trashed> Workspace::InTrash() const {
  const std::lock_guard lock(FilesMutex());
  auto things = ListTrash(root_);
  const auto marks = TrashMarks(root_);
  for (auto& thing : things) {
    const auto mark = marks.find(thing.id);
    if (mark != marks.end()) thing.leaves = mark->second;
  }
  return things;
}

std::optional<int> Workspace::TrashDays() const {
  const std::lock_guard lock(FilesMutex());
  return mandua::TrashDays(root_);
}

void Workspace::SetTrashDays(std::optional<int> days) {
  const std::lock_guard lock(FilesMutex());
  mandua::SetTrashDays(root_, days);
}

std::string Workspace::TrashNotice() const {
  const std::lock_guard lock(FilesMutex());
  return AboutTrashMarks(TrashMarks(root_));
}

std::size_t Workspace::CheckTrash() {
  const std::lock_guard lock(FilesMutex());
  return mandua::CheckTrash(root_, Now().day);
}

std::optional<Restored> Workspace::RestoreTrashed(std::string_view id) {
  std::optional<BackFromTrash> back;
  {
    const std::lock_guard lock(FilesMutex());
    back = RestoreFromTrash(root_, id);
  }
  if (!back) return std::nullopt;
  Announce();
  constexpr std::string_view ending = ".md";
  if (!back->folder && back->path.ends_with(ending)) {
    back->path.resize(back->path.size() - ending.size());
  }
  return Restored{std::move(back->path), back->folder, back->already};
}

std::optional<Restored> Workspace::RestoreLast() {
  for (const Trashed& thing : InTrash()) {
    if (thing.elsewhere) continue;
    if (auto restored = RestoreTrashed(thing.id)) return restored;
  }
  return std::nullopt;
}

bool Workspace::EraseTrashed(std::string_view id) {
  const std::lock_guard lock(FilesMutex());
  return EraseFromTrash(root_, id);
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

std::vector<std::string> Workspace::OtherVersions(std::string_view id) const {
  return mandua::OtherVersions(store_.List(), id);
}

std::string Workspace::KeepVersion(std::string_view id) {
  if (!store_.Read(id)) {
    throw std::invalid_argument(Tr("Note not found: {0}", id));
  }
  auto name = SharedName(id);
  {
    const std::lock_guard lock(FilesMutex());
    // First the others: if it stops halfway, no name was taken from any.
    for (const auto& other : OtherVersions(id)) {
      static_cast<void>(MoveToTrash(root_, other + ".md"));
    }
    if (name != id) {
      store_.Rename(id, name);
      RenameRecentNotes(root_, [&](const std::string& note) {
        return note == id ? name : note;
      });
    }
  }
  Announce();
  return name;
}

std::optional<std::string> Workspace::Trash(std::string_view id) {
  if (!store_.Read(id)) return std::nullopt;
  std::string deletion;
  {
    const std::lock_guard lock(FilesMutex());
    deletion = MoveToTrash(root_, std::string(id) + ".md");
  }
  Announce();
  return deletion;
}

std::vector<std::string> Workspace::TrashNotes(
    const std::vector<std::string>& ids) {
  std::vector<std::string> deletions;
  try {
    for (const auto& id : ids) {
      if (auto deletion = Trash(id)) deletions.push_back(std::move(*deletion));
    }
  } catch (const std::exception&) {
    for (const auto& deletion : deletions) {
      static_cast<void>(RestoreTrashed(deletion));
    }
    throw;
  }
  return deletions;
}

std::string Workspace::TrashFolder(std::string_view path) {
  // Says what is wrong with it.
  static_cast<void>(MovableFolder(path));
  std::string deletion;
  {
    const std::lock_guard lock(FilesMutex());
    deletion = MoveToTrash(root_, path);
  }
  Announce();
  return deletion;
}

}  // namespace mandua
