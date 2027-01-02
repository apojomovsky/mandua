#pragma once

#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "mandua/attachments.h"
#include "mandua/copy.h"
#include "mandua/markdown_store.h"
#include "mandua/note_order.h"
#include "mandua/task_details.h"
#include "mandua/tasks.h"
#include "mandua/trash.h"

namespace mandua {

class SearchIndex;
struct TextMatch;

/** @brief What was written in a note. */
struct Rewrite {
  /** @brief The note. */
  std::string id;
  /** @brief Its contents before. */
  std::string before;
  /** @brief Its contents after. */
  std::string after;
};

/** @brief A task that was deleted. */
struct DeletedTask {
  /** @brief What was written in its note. */
  Rewrite note;
  /** @brief Its lines. */
  std::string lines;
};

/** @brief Outcome of saving an edited note. */
struct SaveResult {
  /** @brief Identifier that now holds the edited contents. */
  std::string id;
  /** @brief True if the contents were saved as a separate conflict copy. */
  bool conflict;
};

/** @brief Outcome of moving a folder. */
struct FolderMove {
  /** @brief New path of the folder. */
  std::string path;
  /** @brief Previous and new identifiers of the notes in it. */
  std::vector<std::pair<std::string, std::string>> notes;
  /** @brief Other notes whose links were rewritten. */
  std::vector<std::string> relinked;
};

/** @brief A note or folder that came back from the trash. */
struct Restored {
  /** @brief Where it is now, without the extension of a note. */
  std::string path;
  /** @brief Whether it is a folder. */
  bool folder = false;
  /** @brief Whether the same note was there already. */
  bool already = false;
};

/** @brief A line of another note linking to a note. */
struct Backlink {
  /** @brief Note holding the link. */
  std::string id;
  /** @brief Line number, from 1. */
  std::size_t line;
  /** @brief That line, possibly shortened. */
  std::string text;
};

/** @brief Where a link leads. */
struct LinkedNote {
  /** @brief Note identifier. */
  std::string id;
  /** @brief Byte where the heading that the link names begins, if it does. */
  std::optional<std::size_t> at;
  /** @brief Whether the note was made by following the link. */
  bool created = false;
};

/** @brief A wiki link written in a note. */
struct OutgoingLink {
  /** @brief Target as written. */
  std::string target;
  /** @brief Note it means; empty if there is none yet. */
  std::optional<std::string> id;
};

/** @brief Notes in the order that was chosen for the list of them. */
struct ListedNotes {
  /** @brief Entries for BuildTree. */
  std::vector<std::string> ids;
  /** @brief When they changed, if that is the order; otherwise none. */
  NoteDates dates;
};

/** @brief Application operations on a notes directory, shared by interfaces. */
class Workspace {
 public:
  /** @brief Opens or creates a notes directory.
   * @param root Directory holding the notes.
   * @throws std::filesystem::filesystem_error on filesystem errors.
   */
  explicit Workspace(const std::filesystem::path& root);

  /** @brief Closes the search index. */
  ~Workspace();

  /** @brief Gets the notes directory.
   * @return Directory given at construction.
   */
  [[nodiscard]] const std::filesystem::path& Root() const { return root_; }

  /** @brief Lists notes, optionally filtered.
   * @param query Words that are all in the path or at the start of words of
   *   the text, in any order, whatever their case and accents; empty lists
   *   all.
   * @return Matching identifiers, folders before notes at every level.
   * @throws std::runtime_error if notes or the index cannot be read.
   */
  [[nodiscard]] std::vector<std::string> Notes(std::string_view query = {});

  /** @brief Finds notes by their text; see SearchIndex::Find.
   * @param query Words separated by spaces.
   * @param limit Most notes to return.
   * @param skip Tells which notes to leave out; may be empty.
   * @return Notes and their text, best first.
   * @throws std::runtime_error if notes or the index cannot be read.
   */
  [[nodiscard]] std::vector<TextMatch> FindText(
      std::string_view query, std::size_t limit,
      const std::function<bool(const std::string&)>& skip);

  /** @brief Reads notes from the index; see SearchIndex::Read.
   * @param ids Notes to read.
   * @param use Receives the place of each in `ids` and its text.
   * @throws std::runtime_error if notes or the index cannot be read.
   */
  void ReadIndexed(
      const std::vector<std::string>& ids,
      const std::function<void(std::size_t, const std::string&)>& use);

  /** @brief Lists what the sidebar shows: every note and empty folder.
   * @return Entries for BuildTree, where empty folders end in `/`.
   * @throws std::runtime_error if the directory cannot be read.
   */
  [[nodiscard]] std::vector<std::string> Tree() const;

  /** @brief Lists what the sidebar shows, in the order that was chosen.
   *
   * What was searched is in no folder; SearchRows() says what to show of it.
   * @param query What was searched there, as for Notes(); empty lists all, as
   *   Tree() does.
   * @param order Order to follow.
   * @return The notes and folders, and their dates if they are needed.
   * @throws std::runtime_error if notes or the index cannot be read.
   */
  [[nodiscard]] ListedNotes Listed(std::string_view query, NoteOrder order);

  /** @brief Lists the folders holding nothing but hidden files.
   * @return Sorted paths; folders that only hold such folders are left out.
   * @throws std::runtime_error if the directory cannot be read.
   */
  [[nodiscard]] std::vector<std::string> EmptyFolders() const {
    return store_.EmptyFolders();
  }

  /** @brief Creates an empty folder.
   * @param name Name, as accepted by Create.
   * @return Path of the folder.
   * @throws std::invalid_argument if the name is unusable or already taken.
   * @throws std::runtime_error if the folder cannot be created.
   */
  std::string CreateFolder(std::string_view name);

  /** @brief Removes an empty folder.
   * @param path Path of the folder.
   * @throws std::invalid_argument if it is absent or holds anything.
   * @throws std::runtime_error if the folder cannot be removed.
   */
  void RemoveFolder(std::string_view path);

  /** @brief Reads a note.
   * @param id Note identifier.
   * @return Contents, or an empty optional if absent.
   * @throws std::runtime_error if the note cannot be read.
   */
  [[nodiscard]] std::optional<std::string> Read(std::string_view id) const;

  /** @brief Creates a note headed by the given name.
   * @param name Filename, optionally preceded by folders separated by `/`;
   * spaces around each part are removed.
   * @return Identifier of the new note.
   * @throws std::invalid_argument if the name is unusable or already taken.
   * @throws std::runtime_error if the note cannot be written.
   */
  std::string Create(std::string_view name);

  /** @brief When a note that nobody has named gets its name. */
  enum class Naming {
    /** @brief Once its first line is finished. */
    kWhenFinished,
    /** @brief At once, with what there is. */
    kNow,
  };

  /** @brief Writes a new note that has no name yet, which NameFromText() gives.
   *
   * Until then it is kept out of the notes, where NameLeftNew() finds it. One
   * without text leaves nothing behind. There is one for each folder.
   * @param folder Where the note goes; empty for the top level.
   * @param text Its contents.
   * @param naming When to name it.
   * @return Its identifier once it is a note like any other, or an empty
   * optional if it still has no name.
   * @throws std::runtime_error if it cannot be written. What was written before
   * is still there.
   */
  std::optional<std::string> SaveNew(std::string_view folder,
                                     std::string_view text, Naming naming);

  /** @brief Names the notes of SaveNew() that were left without a name, as when
   * the app was ended.
   * @return Their identifiers.
   * @throws std::runtime_error if one cannot be moved. None is lost.
   */
  std::vector<std::string> NameLeftNew();

  /** @brief Copies a note beside itself, as `<name> copy`.
   * @param id Existing note identifier.
   * @return Identifier of the copy, numbered if there was one already.
   * @throws std::invalid_argument if the note is absent.
   * @throws std::runtime_error if the copy cannot be written.
   */
  std::string Duplicate(std::string_view id);

  /** @brief Saves an edit without overwriting changes made elsewhere.
   * @param id Note identifier.
   * @param original Contents the edit started from.
   * @param edited New contents.
   * @return Where the edited contents were stored.
   * @throws std::runtime_error if the note cannot be written.
   */
  SaveResult Save(std::string_view id, std::string_view original,
                  std::string_view edited);

  /** @brief Finds the other versions of a note; see mandua::OtherVersions().
   * @param id Note identifier.
   * @return Identifiers.
   * @throws std::runtime_error if the directory cannot be read.
   */
  [[nodiscard]] std::vector<std::string> OtherVersions(
      std::string_view id) const;

  /** @brief Keeps one version of a note and moves the others to the trash.
   *
   * Links to the note mean that version from then on.
   * @param id The one to keep.
   * @return Its identifier now, which is the name that they shared.
   * @throws std::invalid_argument if it is absent.
   * @throws std::runtime_error if a note cannot be moved.
   */
  std::string KeepVersion(std::string_view id);

  /** @brief Moves a note to the trash directory.
   * @param id Note identifier.
   * @return Identifier of the deletion, or an empty optional if the note was
   * absent.
   * @throws std::runtime_error if the note cannot be moved.
   */
  std::optional<std::string> Trash(std::string_view id);

  /** @brief Moves notes to the trash directory, either all of them or none.
   * @param ids Note identifiers. Those that are absent are skipped.
   * @return Identifiers of the deletions.
   * @throws std::runtime_error if a note cannot be moved.
   */
  std::vector<std::string> TrashNotes(const std::vector<std::string>& ids);

  /** @brief Gives a note a new name, possibly in another folder.
   *
   * Wiki links are rewritten so that they keep meaning the same notes. A title
   * at its beginning that is its old name becomes the new one.
   * @param id Existing note identifier.
   * @param name New name, as accepted by Create.
   * @param relinked If not null, receives the other notes rewritten.
   * @return New identifier.
   * @throws std::invalid_argument if the note is absent, the name is unusable
   * or another note has it.
   * @throws std::runtime_error if the note cannot be moved.
   */
  std::string Rename(std::string_view id, std::string_view name,
                     std::vector<std::string>* relinked = nullptr);

  /** @brief Moves notes to a folder, which is created if it is not there.
   *
   * Either all of them move or none does, and links are rewritten once.
   * @param ids Existing notes.
   * @param folder Its path; empty for the top level.
   * @return The folder, where each note that was elsewhere went, and what
   * changed. MoveBack undoes it.
   * @throws std::invalid_argument if a note is missing, or the folder has or
   * would get two with the same name.
   */
  FolderMove MoveNotes(const std::vector<std::string>& ids,
                       std::string_view folder);

  /** @brief Takes back what MoveNotes did.
   * @param move What it returned.
   * @return Where each note went, and what changed.
   * @throws std::invalid_argument if a note is no longer there, or its old
   * place was taken.
   */
  FolderMove MoveBack(const FolderMove& move);

  /** @brief Gives a folder a new name, possibly inside another folder.
   *
   * Everything in it moves along, and links are rewritten as by Rename.
   * @param path Existing folder.
   * @param name New name, as accepted by CreateFolder.
   * @return Where it went and what changed.
   * @throws std::invalid_argument if the folder is absent or holds the
   * attachments, or the name is unusable, taken or inside the folder.
   * @throws std::runtime_error if the folder cannot be moved.
   */
  FolderMove RenameFolder(std::string_view path, std::string_view name);

  /** @brief Moves a folder and everything in it to the trash directory.
   * @param path Existing folder.
   * @throws std::invalid_argument if it is absent or holds the attachments.
   * @return Identifier of the deletion.
   * @throws std::runtime_error if the folder cannot be moved.
   */
  std::string TrashFolder(std::string_view path);

  /** @brief Lists the trash, the latest deletion first.
   * @return What can be restored.
   */
  [[nodiscard]] std::vector<Trashed> InTrash() const;

  /** @brief Tells how long things stay in the trash of this device.
   * @return Days, or an empty optional if nothing is erased by itself.
   */
  [[nodiscard]] std::optional<int> TrashDays() const;

  /** @brief Chooses how long things stay in the trash of this device.
   * @param days The days; empty for ever.
   * @throws std::invalid_argument if they are too few or too many.
   * @throws std::runtime_error if it cannot be kept.
   */
  void SetTrashDays(std::optional<int> days);

  /** @brief Tells what is about to be erased from the trash.
   * @return A sentence for the user; empty if nothing is.
   */
  [[nodiscard]] std::string TrashNotice() const;

  /** @brief Erases what stayed long enough in the trash, and marks what will
   * soon have. Only apps with a window or screen do this.
   * @return How many things were erased.
   * @throws std::runtime_error if the marks cannot be kept.
   */
  std::size_t CheckTrash();

  /** @brief Puts back what a deletion moved to the trash.
   * @param id Identifier of the deletion.
   * @return What came back, or an empty optional if it is not in the trash.
   * @throws std::runtime_error if it cannot be moved.
   */
  std::optional<Restored> RestoreTrashed(std::string_view id);

  /** @brief Erases for good what a deletion moved to the trash.
   * @param id Identifier of the deletion.
   * @return False if it is not in the trash.
   * @throws std::runtime_error if it cannot be erased.
   */
  bool EraseTrashed(std::string_view id);

  /** @brief Puts back what was last moved to the trash on this device.
   *
   * It goes where it was, or beside what has its name now. Calling it again
   * restores what was trashed before that.
   * @return What came back, or an empty optional if there is nothing left.
   * @throws std::runtime_error if it cannot be moved.
   */
  std::optional<Restored> RestoreLast();

  /** @brief Writes all notes and their files to one; see mandua::SaveCopy().
   * @param file Where to.
   * @return What it has.
   */
  [[nodiscard]] Copied SaveCopy(const std::filesystem::path& file) const;

  /** @brief Adds what a copy has; see mandua::BringBackCopy().
   * @param file The copy.
   * @return What was added.
   */
  BroughtBack BringBackCopy(const std::filesystem::path& file);

  /** @brief Follows a wiki link, creating the note if there is none.
   * @param from Note holding the link.
   * @param target Target as written.
   * @return The linked note.
   * @throws std::invalid_argument if the target cannot name a note.
   * @throws std::runtime_error if the note cannot be created.
   */
  LinkedNote OpenLink(std::string_view from, std::string_view target);

  /** @brief Takes back a note made by following a link, to the trash.
   * @param id The note.
   * @return False if somebody wrote in it since, or it is gone; then it stays.
   * @throws std::runtime_error if the note cannot be moved.
   */
  bool TakeBackLinked(std::string_view id);

  /** @brief Finds the wiki links of a text that lead to no note.
   * @param from Note holding it.
   * @param source Its contents, which may not be saved yet.
   * @return Their targets as written. Following one creates its note.
   */
  [[nodiscard]] std::set<std::string> MissingLinks(
      std::string_view from, std::string_view source) const;

  /** @brief Follows a relative Markdown link, or one to a heading.
   * @param from Note holding the link.
   * @param target Target as written.
   * @return The linked note, or an empty optional if there is none.
   */
  [[nodiscard]] std::optional<LinkedNote> FollowLink(
      std::string_view from, std::string_view target) const;

  /** @brief Finds the lines of other notes that link to a note.
   * @param id Note identifier.
   * @return Backlinks ordered by note, then position.
   * @throws std::runtime_error if notes or the index cannot be read.
   */
  [[nodiscard]] std::vector<Backlink> Backlinks(std::string_view id);

  /** @brief Gets what is due in all notes.
   * @param today The day of the device.
   * @param ahead How many days after today to go.
   * @return Tasks that are not done, until then.
   * @throws std::runtime_error if notes or the index cannot be read.
   */
  [[nodiscard]] Agenda DueTasks(Day today, int ahead = kSoonDays);

  /** @brief Changes a task that was shown by DueTasks.
   * @param id Its note.
   * @param line Line number where it was.
   * @param text The whole line as it was.
   * @param change What to change.
   * @param today The day of the device.
   * @return Contents of the note before and after, or an empty optional if
   * the line is not there any more, and then nothing is written.
   * @throws std::runtime_error if the note cannot be read or written.
   */
  std::optional<std::pair<std::string, std::string>> EditTask(
      std::string_view id, std::size_t line, std::string_view text,
      const TaskChange& change, Day today);

  /** @brief Changes one part of a task that is open.
   * @param id Its note.
   * @param seen The task as it was shown.
   * @param change What to change.
   * @param today The day of the device.
   * @return What came of it, and what was written, which is nothing unless its
   * kind is `kWritten`. A change of another part meanwhile is kept.
   * @throws std::runtime_error if the note cannot be read or written.
   */
  std::pair<DetailOutcome, Rewrite> ChangeDetails(std::string_view id,
                                                  const TaskDetails& seen,
                                                  const DetailChange& change,
                                                  Day today);

  /** @brief Writes a task at the end of a note, which is made if needed.
   * @param id Note for tasks.
   * @param text What to do, which may end with a date.
   * @param now The time of the device.
   * @param dated Whether it is due today unless it says otherwise.
   * @return The line that was written.
   * @throws std::invalid_argument if there is no text or the name of the note
   * is unusable.
   * @throws std::runtime_error if the note cannot be read or written.
   */
  std::string AddTask(std::string_view id, std::string_view text,
                      const Moment& now, bool dated = false);

  /** @brief Gets the tasks of all notes that are not done: those of lists, and
   * those with a date elsewhere.
   * @return Tasks in no order.
   * @throws std::runtime_error if notes or the index cannot be read.
   */
  [[nodiscard]] std::vector<DueTask> Tasks();

  /** @brief Gets the lists of tasks besides the Inbox.
   * @return Note identifiers in the order of a tree.
   * @throws std::runtime_error if notes or the index cannot be read.
   */
  [[nodiscard]] std::vector<std::string> TaskLists();

  /** @brief Creates a list of tasks.
   * @param name Its name for people.
   * @return Its note.
   * @throws std::invalid_argument if the name is unusable or taken.
   * @throws std::runtime_error if the note cannot be written.
   */
  std::string CreateTaskList(std::string_view name);

  /** @brief Moves a task to the end of another note, with what is below it.
   *
   * It is written there before it is taken from here.
   * @param id Its note.
   * @param line Line number where it was.
   * @param text The whole line as it was.
   * @param to The other note, which is made if needed.
   * @return What was written, or an empty optional if the line is not there any
   * more or the note is the same, and then nothing is.
   * @throws std::runtime_error if a note cannot be read or written.
   */
  std::optional<std::vector<Rewrite>> MoveTask(std::string_view id,
                                               std::size_t line,
                                               std::string_view text,
                                               std::string_view to);

  /** @brief Deletes a task from its note, with what is below it.
   * @param id Its note.
   * @param line Line number where it was.
   * @param text The whole line as it was.
   * @return What it was, or an empty optional if the line is not there any
   * more, and then nothing is written.
   * @throws std::runtime_error if the note cannot be read or written.
   */
  std::optional<DeletedTask> DeleteTask(std::string_view id, std::size_t line,
                                        std::string_view text);

  /** @brief Brings a deleted task back to its place, or to the end of its note
   * if that changed since.
   * @param task What was deleted.
   * @throws std::runtime_error if the note cannot be read or written.
   */
  void RestoreTask(const DeletedTask& task);

  /** @brief Takes back what was written in some notes, the last one first.
   * @param rewrites What was written.
   * @return False if any of them changed since; then nothing is written.
   * @throws std::runtime_error if a note cannot be read or written.
   */
  bool TakeBack(const std::vector<Rewrite>& rewrites);

  /** @brief Gets the notes that changed last, on any device.
   * @param limit How many at most.
   * @return Notes with the time of their files, the latest first; no lists of
   * tasks.
   * @throws std::filesystem::filesystem_error on filesystem errors.
   */
  [[nodiscard]] std::vector<NoteStamp> LastChanged(std::size_t limit);

  /** @brief Gets the wiki links written in a note.
   * @param id Note identifier.
   * @return Links in order of appearance; empty if the note is absent.
   * @throws std::runtime_error if notes cannot be read.
   */
  [[nodiscard]] std::vector<OutgoingLink> Links(std::string_view id) const;

  /** @brief Gets the targets to offer while a link is typed.
   * @param from Note being edited.
   * @return Shortest target for every other note, sorted.
   * @throws std::runtime_error if notes cannot be read.
   */
  [[nodiscard]] std::vector<std::string> LinkNames(std::string_view from) const;

  /** @brief Stores a file for a note to link to; see SaveAttachment.
   * @param id Note identifier.
   * @param name Preferred filename.
   * @param bytes Contents.
   * @return Where it was stored and the Markdown for it.
   * @throws std::invalid_argument if the note is unsafe or the file too large.
   * @throws std::runtime_error if the file cannot be written.
   */
  Attachment Attach(std::string_view id, std::string_view name,
                    std::string_view bytes);

  /** @brief Makes the next search observe external changes. */
  void InvalidateIndex() { index_stale_ = true; }

  /** @brief Reports every change made through this object.
   * @param listener Called after notes are written, moved or trashed.
   */
  void OnChange(std::function<void()> listener) {
    changed_ = std::move(listener);
  }

 private:
  using Moves = std::vector<std::pair<std::string, std::string>>;
  std::vector<std::string> Relocate(const Moves& moves);
  void Announce();
  [[nodiscard]] std::filesystem::path MovableFolder(
      std::string_view path) const;
  std::vector<std::string> Relink(
      const std::vector<std::string>& before,
      const std::function<std::string(const std::string&)>& renames);
  void RefreshIndex();

  std::function<void()> changed_;
  std::string PlaceNew(const MarkdownStore& unnamed, const std::string& id);

  std::filesystem::path root_;
  MarkdownStore store_;
  std::unique_ptr<SearchIndex> index_;
  std::vector<std::string> ids_;
  std::vector<NoteStamp> stamps_;
  bool index_stale_ = true;
};

}  // namespace mandua
