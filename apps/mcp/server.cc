#include "mcp/server.h"

#include <sodium.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "mandua/about.h"
#include "mandua/dates.h"
#include "mandua/fuzzy.h"
#include "mandua/settings.h"
#include "mandua/tasks.h"
#include "mandua/text.h"

namespace mandua::mcp {
namespace {

using Json = nlohmann::json;

constexpr const char* kModern = "2026-07-28";
constexpr std::array<const char*, 4> kLegacy = {"2025-11-25", "2025-06-18",
                                                "2025-03-26", "2024-11-05"};
constexpr const char* kVersionKey = "io.modelcontextprotocol/protocolVersion";
constexpr const char* kInstructions =
    "Markdown notes of the user. Note ids are paths without `.md`, such as "
    "`projects/Roadmap`. Link related notes with [[Name]]. Read a note before "
    "updating it. A `warning` in a result means that notes may be missing or "
    "old: tell the user if it matters.";
constexpr const char* kReadOnly =
    " This connection is read-only: notes cannot be changed.";
constexpr std::size_t kLimit = 200;

/** @brief A request that cannot be answered with a result. */
struct ProtocolError {
  int code;
  std::string message;
  Json data = nullptr;
};

Json Info() {
  return {{"name", "mandua"}, {"version", AboutBuild().version}};
}

std::string Dump(const Json& value) {
  return value.dump(-1, ' ', false, Json::error_handler_t::replace);
}

// Detects concurrent edits; not a security measure.
std::string Revision(std::string_view contents) {
  std::uint64_t hash = 14695981039346656037ULL;
  for (const char c : contents) {
    hash = (hash ^ static_cast<unsigned char>(c)) * 1099511628211ULL;
  }
  std::array<char, 17> text{};
  std::snprintf(text.data(), text.size(), "%016llx",
                static_cast<unsigned long long>(hash));
  return text.data();
}

std::string Argument(const Json& arguments, const char* name) {
  const auto found = arguments.find(name);
  if (found == arguments.end() || !found->is_string()) {
    throw std::invalid_argument(std::string("Missing text argument: ") + name);
  }
  return found->get<std::string>();
}

std::string Text(const Json& arguments, const char* name) {
  auto text = Argument(arguments, name);
  if (!IsValidUtf8(text)) {
    throw std::invalid_argument(std::string("Not UTF-8: ") + name);
  }
  return text;
}

std::string Contents(const Workspace& workspace, const std::string& id) {
  auto contents = workspace.Read(id);
  if (!contents) throw std::invalid_argument("Note not found: " + id);
  if (!IsValidUtf8(*contents)) {
    throw std::invalid_argument("Note is not UTF-8 text: " + id);
  }
  return std::move(*contents);
}

// The first of the lines that have the most words of the query.
std::string Excerpt(std::string_view contents, std::string_view query) {
  const auto words = FoldWords(query);
  std::string_view best;
  std::ptrdiff_t most = 0;
  for (std::size_t at = 0; at < contents.size();) {
    const auto end = std::min(contents.find('\n', at), contents.size());
    const auto line = contents.substr(at, end - at);
    at = end + 1;
    const auto letters = FoldLetters(line).letters;
    const auto found =
        std::count_if(words.begin(), words.end(), [&](const auto& word) {
          return letters.find(word) != std::u32string::npos;
        });
    if (found > most) {
      most = found;
      best = line;
    }
  }
  auto end = std::min(best.size(), std::size_t{200});
  // Do not cut a UTF-8 sequence in half.
  while (end < best.size() &&
         (static_cast<unsigned char>(best[end]) & 0xC0) == 0x80) {
    --end;
  }
  return std::string(best.substr(0, end));
}

Json Listing(const std::vector<std::string>& ids) {
  Json notes = Json::array();
  for (std::size_t i = 0; i < std::min(ids.size(), kLimit); ++i) {
    notes.push_back(ids[i]);
  }
  return {{"notes", notes}, {"total", ids.size()}};
}

Json ListNotes(Workspace& workspace, const Json& arguments) {
  auto ids = workspace.Notes();
  auto folders = workspace.EmptyFolders();
  if (arguments.contains("folder")) {
    const auto prefix = Argument(arguments, "folder") + "/";
    const auto outside = [&](const std::string& path) {
      return !path.starts_with(prefix);
    };
    std::erase_if(ids, outside);
    std::erase_if(folders, outside);
  }
  auto listing = Listing(ids);
  folders.resize(std::min(folders.size(), kLimit));
  listing["empty_folders"] = folders;
  return listing;
}

Json FindNotes(Workspace& workspace, const Json& arguments) {
  return Listing(FuzzyFilter(workspace.Notes(), Argument(arguments, "query")));
}

Json SearchNotes(Workspace& workspace, const Json& arguments) {
  const auto query = Text(arguments, "query");
  workspace.InvalidateIndex();
  const auto ids = workspace.Notes(query);
  Json results = Json::array();
  for (std::size_t i = 0; i < std::min(ids.size(), std::size_t{50}); ++i) {
    const auto contents = workspace.Read(ids[i]).value_or("");
    results.push_back(
        {{"id", ids[i]},
         {"excerpt",
          IsValidUtf8(contents) ? Excerpt(contents, query) : std::string()}});
  }
  return {{"results", results}, {"total", ids.size()}};
}

Json ReadNote(Workspace& workspace, const Json& arguments) {
  const auto id = Argument(arguments, "id");
  const auto contents = Contents(workspace, id);
  return {{"id", id}, {"content", contents}, {"revision", Revision(contents)}};
}

Json Saved(const SaveResult& result, std::string_view contents) {
  return {{"id", result.id},
          {"conflict", result.conflict},
          {"revision", Revision(contents)}};
}

Json CreateNote(Workspace& workspace, const Json& arguments) {
  const bool has_content = arguments.contains("content");
  const auto content = has_content ? Text(arguments, "content") : "";
  const auto id = workspace.Create(Text(arguments, "name"));
  const auto initial = Contents(workspace, id);
  if (!has_content) return Saved({id, false}, initial);
  return Saved(workspace.Save(id, initial, content), content);
}

Json UpdateNote(Workspace& workspace, const Json& arguments) {
  const auto id = Argument(arguments, "id");
  const auto content = Text(arguments, "content");
  const auto current = Contents(workspace, id);
  if (Argument(arguments, "revision") != Revision(current)) {
    throw std::invalid_argument(
        "The note changed since it was read. Read it again, then retry.");
  }
  return Saved(workspace.Save(id, current, content), content);
}

Json AppendToNote(Workspace& workspace, const Json& arguments) {
  const auto id = Argument(arguments, "id");
  const auto text = Text(arguments, "text");
  const auto current = Contents(workspace, id);
  const std::string end =
      current.find("\r\n") == std::string::npos ? "\n" : "\r\n";
  auto edited = current;
  if (!edited.empty() && edited.back() != '\n') edited += end;
  edited += text;
  if (!text.empty() && text.back() != '\n') edited += end;
  return Saved(workspace.Save(id, current, edited), edited);
}

constexpr std::size_t kReadLimit = 5U << 20U;

std::string Decode(const std::string& base64) {
  std::string bytes(base64.size() / 4 * 3 + 3, '\0');
  std::size_t length = 0;
  if (sodium_base642bin(reinterpret_cast<unsigned char*>(bytes.data()),
                        bytes.size(), base64.data(), base64.size(), " \r\n",
                        &length, nullptr,
                        sodium_base64_VARIANT_ORIGINAL) != 0) {
    throw std::invalid_argument("data is not valid base64");
  }
  bytes.resize(length);
  return bytes;
}

std::string Encode(const std::string& bytes) {
  std::string text(
      sodium_base64_ENCODED_LEN(bytes.size(), sodium_base64_VARIANT_ORIGINAL),
      '\0');
  sodium_bin2base64(text.data(), text.size(),
                    reinterpret_cast<const unsigned char*>(bytes.data()),
                    bytes.size(), sodium_base64_VARIANT_ORIGINAL);
  // The length includes the terminator.
  text.pop_back();
  return text;
}

std::string MimeType(std::string extension) {
  for (char& c : extension) {
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  }
  if (extension == ".png") return "image/png";
  if (extension == ".jpg" || extension == ".jpeg") return "image/jpeg";
  if (extension == ".gif") return "image/gif";
  if (extension == ".webp") return "image/webp";
  if (extension == ".pdf") return "application/pdf";
  return "application/octet-stream";
}

Json AttachFile(Workspace& workspace, const Json& arguments) {
  const auto id = Argument(arguments, "id");
  const auto current = Contents(workspace, id);
  const auto attachment = workspace.Attach(id, Text(arguments, "name"),
                                           Decode(Argument(arguments, "data")));
  auto result =
      AppendToNote(workspace, {{"id", id}, {"text", attachment.markdown}});
  result["path"] = attachment.path;
  result["markdown"] = attachment.markdown;
  return result;
}

// The bytes travel as `blob`, which becomes a content block of its own.
Json ReadAttachment(Workspace& workspace, const Json& arguments) {
  const auto file = LinkedFile(workspace.Root(), Argument(arguments, "id"),
                               Argument(arguments, "target"));
  if (!file) throw std::invalid_argument("No such file in the notes");
  if (std::filesystem::file_size(*file) > kReadLimit) {
    throw std::invalid_argument("The file is larger than 5 MiB");
  }
  std::ifstream input(*file, std::ios::binary);
  const std::string bytes{std::istreambuf_iterator<char>(input), {}};
  if (!input) throw std::runtime_error("Cannot read the file");
  return {{"mimeType", MimeType(file->extension().string())},
          {"size", bytes.size()},
          {"blob", Encode(bytes)}};
}

Json TrashNote(Workspace& workspace, const Json& arguments) {
  const auto id = Argument(arguments, "id");
  if (!workspace.Trash(id)) {
    throw std::invalid_argument("Note not found: " + id);
  }
  return {{"id", id}, {"trashed", true}};
}

Json CreateFolder(Workspace& workspace, const Json& arguments) {
  return {{"id", workspace.CreateFolder(Text(arguments, "name"))}};
}

Json RemoveFolder(Workspace& workspace, const Json& arguments) {
  const auto id = Argument(arguments, "id");
  workspace.RemoveFolder(id);
  return {{"id", id}, {"removed", true}};
}

Json RenameFolder(Workspace& workspace, const Json& arguments) {
  const auto move = workspace.RenameFolder(Argument(arguments, "id"),
                                           Text(arguments, "name"));
  return {{"id", move.path},
          {"moved", move.notes.size()},
          {"updated", move.relinked}};
}

Json TrashFolder(Workspace& workspace, const Json& arguments) {
  const auto id = Argument(arguments, "id");
  workspace.TrashFolder(id);
  return {{"id", id}, {"trashed", true}};
}

Json ListTrashed(Workspace& workspace, const Json&) {
  Json things = Json::array();
  for (const auto& thing : workspace.InTrash()) {
    if (!IsValidUtf8(thing.path)) continue;
    Json entry = {{"trash_id", thing.id},
                  {"path", thing.path},
                  {"folder", thing.folder},
                  {"deleted_on_another_device", thing.elsewhere}};
    if (thing.deleted) {
      const auto when =
          MomentOf(std::chrono::floor<std::chrono::minutes>(*thing.deleted));
      entry["deleted"] = WriteDay(when.day) + " " + WriteTime(when.time);
    }
    things.push_back(std::move(entry));
  }
  return {{"trash", things}};
}

Json RestoreTrashed(Workspace& workspace, const Json& arguments) {
  const bool last = !arguments.contains("trash_id");
  const auto restored =
      last ? workspace.RestoreLast()
           : workspace.RestoreTrashed(Argument(arguments, "trash_id"));
  if (!restored) {
    throw std::invalid_argument(last ? "There is nothing to restore"
                                     : "It is no longer in the trash");
  }
  return {{"id", restored->path},
          {"folder", restored->folder},
          {"was_there_already", restored->already}};
}

Json NoteLinks(Workspace& workspace, const Json& arguments) {
  const auto id = Argument(arguments, "id");
  Contents(workspace, id);
  workspace.InvalidateIndex();
  Json backlinks = Json::array();
  for (const auto& link : workspace.Backlinks(id)) {
    const Json entry = {
        {"id", link.id},
        {"line", link.line},
        {"text", IsValidUtf8(link.text) ? link.text : std::string()}};
    backlinks.push_back(entry);
  }
  Json links = Json::array();
  for (const auto& link : workspace.Links(id)) {
    const Json target = link.id ? Json(*link.id) : Json(nullptr);
    const Json entry = {{"target", link.target}, {"id", target}};
    links.push_back(entry);
  }
  Json result;
  result["links"] = links;
  result["backlinks"] = backlinks;
  return result;
}

Json RenameNote(Workspace& workspace, const Json& arguments) {
  std::vector<std::string> relinked;
  Json result;
  result["id"] = workspace.Rename(Argument(arguments, "id"),
                                  Text(arguments, "name"), &relinked);
  result["updated"] = relinked;
  return result;
}

Json MoveNotes(Workspace& workspace, const Json& arguments) {
  const auto ids = arguments.find("ids");
  if (ids == arguments.end() || !ids->is_array() || ids->empty() ||
      !std::all_of(ids->begin(), ids->end(), [](const Json& id) {
        return id.is_string();
      })) {
    throw std::invalid_argument("`ids` has to be a list of notes");
  }
  const auto move = workspace.MoveNotes(ids->get<std::vector<std::string>>(),
                                        Text(arguments, "folder"));
  Json now = Json::array();
  for (const auto& [before, after] : move.notes) now.push_back(after);
  return {{"ids", now}, {"updated", move.relinked}};
}

Json SyncNow(const SyncNotes& sync) {
  const auto report = sync ? sync() : std::nullopt;
  if (!report) {
    throw std::invalid_argument(
        "These notes are on this computer only: their folder is not connected "
        "to a sync server. The user can do it with Connect an Always-On Device "
        "in the "
        "app, or `mandua connect` in a terminal.");
  }
  Json left = Json::array();
  for (const auto& file : report->pending) left.push_back(InALine(file));
  return {{"sent", report->uploaded},       {"received", report->downloaded},
          {"merged", report->merged},       {"trashed", report->trashed},
          {"conflicts", report->conflicts}, {"pending", left}};
}

// As the word in a note, without its name.
std::string RemindWord(const Reminds& reminds) {
  const auto word = WriteReminds(reminds);
  return word.substr(word.find(':') + 1);
}

Json Told(const DueTask& one) {
  const auto& task = one.task;
  Json told = {{"id", one.id},
               {"line", task.line},
               {"text", IsValidUtf8(task.source) ? task.source : ""},
               {"title", IsValidUtf8(task.title) ? task.title : ""}};
  if (!task.due) return told;
  told["due"] = WriteDay(task.due->day);
  if (task.due->time) told["at"] = WriteTime(*task.due->time);
  if (!task.due->reminds.empty()) {
    told["remind"] = RemindWord(task.due->reminds);
  }
  return told;
}

// With its note and its steps, which are in the file and not in the index.
Json TellWhole(const Workspace& workspace, const DueTask& one) {
  Json told = Told(one);
  const auto contents = workspace.Read(one.id);
  if (!contents || !IsValidUtf8(*contents)) return told;
  const auto task = ReadDetails(*contents, one.task.line, one.task.source);
  if (!task) return told;
  if (!task->note.empty()) told["note"] = task->note;
  for (const auto& step : task->steps) {
    Json part = {{"text", step.text}, {"done", step.done}};
    if (step.due) part["due"] = WriteDay(step.due->day);
    told["steps"].push_back(std::move(part));
  }
  return told;
}

// The note of a list, which is told by its name.
std::string ListNote(const Json& arguments) {
  const auto name = Text(arguments, "list");
  // In any language of the app, it is the same file.
  if (name == "Inbox" || name == TaskListName(kInbox)) {
    return std::string(kInbox);
  }
  return std::string(kInbox) + "/" + name;
}

// All tasks of a list, with or without a date.
Json TasksOfList(Workspace& workspace, const std::string& id) {
  const auto lists = workspace.TaskLists();
  if (id != kInbox &&
      std::find(lists.begin(), lists.end(), id) == lists.end()) {
    throw std::invalid_argument("There is no such list");
  }
  Json all = Json::array();
  std::size_t total = 0;
  for (const auto& one : workspace.Tasks()) {
    if (one.id != id || ++total > kLimit) continue;
    all.push_back(TellWhole(workspace, one));
  }
  return {{"today", WriteDay(Now().day)}, {"tasks", all}, {"total", total}};
}

Json ListTasks(Workspace& workspace, const Json& arguments) {
  const auto now = Now();
  int ahead = kSoonDays;
  if (arguments.contains("until")) {
    const auto day = ReadDay(Argument(arguments, "until"));
    if (!day) throw std::invalid_argument("`until` has to be like 2027-01-31");
    ahead = DaysBetween(now.day, *day);
  }
  workspace.InvalidateIndex();
  if (arguments.contains("list")) {
    return TasksOfList(workspace, ListNote(arguments));
  }
  const auto agenda = workspace.DueTasks(now.day, ahead);
  Json result = {{"today", WriteDay(now.day)}};
  const auto list = [&](const char* name, const std::vector<DueTask>& tasks) {
    Json all = Json::array();
    for (std::size_t i = 0; i < std::min(tasks.size(), kLimit); ++i) {
      all.push_back(TellWhole(workspace, tasks[i]));
    }
    result[name] = all;
  };
  list("overdue", agenda.overdue);
  list("due_today", agenda.today);
  list("later", agenda.soon);
  result["total"] =
      agenda.overdue.size() + agenda.today.size() + agenda.soon.size();
  Json lists = Json::array({"Inbox"});
  for (const auto& id : workspace.TaskLists()) {
    lists.push_back(TaskListName(id));
  }
  result["lists"] = lists;
  return result;
}

Json AddTask(Workspace& workspace, const Json& arguments) {
  if (arguments.contains("id") && arguments.contains("list")) {
    throw std::invalid_argument("A task goes to a `list` or to a note, `id`");
  }
  const auto id = arguments.contains("id")     ? Text(arguments, "id")
                  : arguments.contains("list") ? ListNote(arguments)
                                               : std::string(kInbox);
  const auto text = Text(arguments, "text");
  return {{"id", id}, {"text", workspace.AddTask(id, text, Now())}};
}

std::size_t NumberOf(const Json& arguments, const char* name) {
  const auto found = arguments.find(name);
  if (found == arguments.end()) return 1;
  if (found->is_number_unsigned()) return found->get<std::size_t>();
  return static_cast<std::size_t>(
      std::strtoul(Argument(arguments, name).c_str(), nullptr, 10));
}

std::size_t LineOf(const Json& arguments) {
  return NumberOf(arguments, "line");
}

std::optional<bool> DoneOf(const Json& arguments) {
  const auto done = arguments.find("done");
  if (done == arguments.end()) return std::nullopt;
  if (*done != "true" && *done != "false" && !done->is_boolean()) {
    throw std::invalid_argument("`done` has to be true or false");
  }
  return *done == "true" || *done == true;
}

[[noreturn]] void ThrowChanged() {
  throw std::invalid_argument(
      "That task changed since it was read. List the tasks again, then "
      "retry.");
}

// To another list, which is made if it is not there.
Json FileTask(Workspace& workspace, const Json& arguments) {
  const auto id = Argument(arguments, "id");
  for (const char* other : {"done", "due", "remind"}) {
    if (arguments.contains(other)) {
      throw std::invalid_argument("`list` goes by itself: change it before");
    }
  }
  if (!IsTaskList(id)) {
    throw std::invalid_argument(
        "Only tasks of lists go to another; this one is part of a note");
  }
  const auto to = ListNote(arguments);
  if (!workspace.MoveTask(id, LineOf(arguments), Text(arguments, "text"), to)) {
    ThrowChanged();
  }
  return {{"id", to}};
}

Json DeleteTask(Workspace& workspace, const Json& arguments) {
  const auto id = Argument(arguments, "id");
  const auto deleted =
      workspace.DeleteTask(id, LineOf(arguments), Text(arguments, "text"));
  if (!deleted) ThrowChanged();
  return {{"id", id},
          {"deleted", deleted->lines},
          {"revision", Revision(deleted->note.after)}};
}

// The parts of a task that people change in an open one.
Json ChangePart(Workspace& workspace, const Json& arguments) {
  using Kind = DetailChange::Kind;
  const auto id = Argument(arguments, "id");
  const bool step = arguments.contains("step");
  const auto parts = static_cast<int>(arguments.contains("title")) +
                     static_cast<int>(arguments.contains("note")) +
                     static_cast<int>(step);
  if (parts != 1 || arguments.contains("due") || arguments.contains("remind") ||
      arguments.contains("list") || (!step && arguments.contains("done")) ||
      (step && arguments.contains("done") == arguments.contains("step_text"))) {
    throw std::invalid_argument(
        "Change one thing at a time: `title`, `note`, or a `step` with "
        "`step_text` or `done`");
  }
  const auto contents = workspace.Read(id);
  const auto task = contents ? ReadDetails(*contents, LineOf(arguments),
                                           Text(arguments, "text"))
                             : std::nullopt;
  if (!task) ThrowChanged();
  DetailChange change;
  if (step) {
    const auto number = NumberOf(arguments, "step");
    const auto last = task->steps.size();
    if (number < 1 || number > last + 1) {
      throw std::invalid_argument("`step` goes from 1 to one past the last");
    }
    change.step = number - 1;
    if (const auto done = DoneOf(arguments)) {
      if (number > last) throw std::invalid_argument("No such step");
      change.kind = Kind::kTick;
      if (task->steps[change.step].done == *done) {
        return {{"id", id}, {"text", Text(arguments, "text")}};
      }
    } else {
      change.kind = Kind::kStep;
      change.text = Text(arguments, "step_text");
    }
  } else if (arguments.contains("title")) {
    change = {Kind::kText, Text(arguments, "title")};
  } else {
    change = {Kind::kNote, Text(arguments, "note")};
  }
  const auto [came, written] =
      workspace.ChangeDetails(id, *task, change, Now().day);
  if (came.kind != DetailOutcome::Kind::kWritten) ThrowChanged();
  const auto& source = came.task.source;
  auto line = source.substr(0, source.find('\n'));
  if (line.ends_with('\r')) line.pop_back();
  return {{"id", id},
          {"text", line},
          {"line", came.task.line},
          {"revision", Revision(written.after)}};
}

Json ChangeTask(Workspace& workspace, const Json& arguments) {
  for (const char* part : {"title", "note", "step", "step_text"}) {
    if (arguments.contains(part)) return ChangePart(workspace, arguments);
  }
  if (arguments.contains("list")) return FileTask(workspace, arguments);
  const auto id = Argument(arguments, "id");
  const auto text = Text(arguments, "text");
  TaskChange change;
  change.done = DoneOf(arguments);
  if (arguments.contains("due")) {
    const auto due = Text(arguments, "due");
    change.move = true;
    if (due != "none") {
      const auto now = Now();
      const auto phrase = ReadPhrase(due, now);
      if (!phrase) throw std::invalid_argument("Not a date: " + due);
      const auto before = DueAt(text, 0);
      change.due = phrase->When(now, before);
    }
  }
  if (arguments.contains("remind")) {
    const auto word = Text(arguments, "remind");
    if (!change.move) change.due = DueAt(text, 0);
    if (!change.due) {
      throw std::invalid_argument("A task without a date cannot remind");
    }
    const auto reminds = ReadReminds("remind:" + word);
    // All of them have to be possible, not only some.
    if (word != "default" &&
        (reminds.empty() || RemindsFor(*change.due, reminds) != reminds)) {
      throw std::invalid_argument(
          "`remind` has to be like 10m or 1h, for a task with a time, or like "
          "1d, 2w or 09:00 for any; several of them, like 0m,1h; or no or "
          "default");
    }
    change.due->reminds = reminds;
    change.move = true;
  }
  const auto changed =
      workspace.EditTask(id, LineOf(arguments), text, change, Now().day);
  if (!changed) ThrowChanged();
  Json result = {{"id", id}, {"revision", Revision(changed->second)}};
  if (change.done == true && !change.move) {
    const auto tick = TickTask(text, 0, Now().day);
    if (tick && tick->next) result["next"] = WriteDay(tick->next->day);
  }
  return result;
}

// The file travels as `blob`, as attachments do.
Json ExportPdf(const Options& options, const Json& arguments) {
  const auto id = Argument(arguments, "id");
  if (!options.pdf) throw std::runtime_error("Exporting is not installed here");
  const auto pdf = options.pdf(id, arguments.value("format", ""));
  Json result = {{"name", id.substr(id.find_last_of('/') + 1) + ".pdf"},
                 {"mimeType", "application/pdf"},
                 {"blob", Encode(pdf.bytes)}};
  if (!pdf.problems.empty()) result["problems"] = pdf.problems;
  return result;
}

struct Tool {
  const char* name;
  const char* description;
  /** @brief Space-separated argument names; a trailing `?` marks optional, and
   * `[]` a list of texts. */
  const char* arguments;
  bool read_only;
  bool destructive;
  /** @brief Null for those that need more than the workspace. */
  Json (*run)(Workspace&, const Json&);
};

constexpr std::array<Tool, 25> kTools = {{
    {"list_notes",
     "List note ids and empty folders, optionally only those inside a "
     "folder.",
     "folder?", true, false, ListNotes},
    {"find_notes", "Find notes whose id fuzzily matches the query.", "query",
     true, false, FindNotes},
    {"search_notes",
     "Finds the notes that have every word, in the text or the id, in any "
     "order and whatever the accents.",
     "query", true, false, SearchNotes},
    {"read_note", "Read a note and its current revision.", "id", true, false,
     ReadNote},
    {"create_note",
     "Create a new note. `name` may include folders, like `projects/Roadmap`.",
     "name content?", false, false, CreateNote},
    {"update_note",
     "Replace a note's Markdown. `revision` comes from read_note.",
     "id content revision", false, true, UpdateNote},
    {"append_to_note", "Add Markdown at the end of a note.", "id text", false,
     false, AppendToNote},
    {"attach_file",
     "Store a file (base64 `data`) and append its link to a note.",
     "id name data", false, false, AttachFile},
    {"read_attachment",
     "Read a file a note links to. `target` is the link as written.",
     "id target", true, false, ReadAttachment},
    {"list_tasks",
     "List the tasks of all notes that are not done and have a date: overdue, "
     "due today and later. A task is a checklist line such as "
     "`- [ ] Pay rent due:2027-01-31 at:21:00`. `until` is the last day, as "
     "2027-01-31; if absent, a week from today. The user is reminded at the "
     "time of a task, unless `remind` says otherwise; without a time, only if "
     "it is there. `lists` has the names of the user's lists of tasks, whose "
     "tasks need no date: with `list`, which is one of them, all of its tasks "
     "are given instead. One may have a `note` and `steps`, which are "
     "indented below it.",
     "until? list?", true, false, ListTasks},
    {"add_task",
     "Add a task to the Inbox, or to a `list`, which is made if there is none "
     "with that name, or to a note, `id`. The text may end with a date in "
     "English or Spanish, like `tomorrow 9pm`, or how it repeats, like `every "
     "friday 9pm` or `every 2 weeks`; without one the task has none, and in a "
     "note it is then only a line. After the date it may say "
     "when to remind: `remind:10m`, "
     "`remind:1h`, `remind:1d` or `remind:2w` before its time, "
     "`remind:09:00`, several like `remind:0m,1h,1d`, or `remind:no`. Days and "
     "weeks are at 09:00 for a task without a time.",
     "text list? id?", false, false, AddTask},
    {"change_task",
     "Tick or move a task. `id`, `line` and `text` are as list_tasks gives "
     "them. `done` is true or false; one that repeats goes to its next date "
     "instead, told as `next`. `due` is a date like `2027-01-31 21:00` "
     "or `next friday`, or `none` to take it away. `remind` is `10m`, `1h`, "
     "`1d` or `2w` before its time, a time like `09:00`, several of them like "
     "`0m,1h,1d`, `no`, or `default` for the usual. `list`, without any of "
     "those, moves a task of a list to another one, which is made if needed. "
     "What is written in it is changed one thing at a time: `title` is its "
     "text without the date; `note` replaces its note, and an empty one takes "
     "it away; `step` is the number of a step, from 1, with `done` or with "
     "`step_text`, where an empty one removes it, and one past the last adds "
     "it. `text` in the result is its new line.",
     "id line text done? due? remind? list? title? note? step? step_text?",
     false, true, ChangeTask},
    {"delete_task",
     "Delete a task, with what is indented below it. `id`, `line` and `text` "
     "are as list_tasks gives them. It does not go to the trash: `deleted` in "
     "the result is what it was. To finish one, use change_task.",
     "id line text", false, true, DeleteTask},
    {"export_pdf",
     "Get a note as a PDF file, to share or print. It writes nothing: the file "
     "is in the result. `format` is `page`, `phone` to be read on one, or "
     "`custom` for what the user has set up; if absent, what they chose last.",
     "id format?", true, false, nullptr},
    {"note_links",
     "Get the [[wiki links]] a note contains and the lines of other notes that "
     "link to it.",
     "id", true, false, NoteLinks},
    {"rename_note",
     "Rename or move a note, rewriting [[wiki links]] to it. `name` may "
     "include folders, like `work/Plan`.",
     "id name", false, false, RenameNote},
    {"move_notes",
     "Move one or several notes to a folder, rewriting [[wiki links]] to them. "
     "`folder` is created if there is none, and empty means no folder. If one "
     "cannot be moved, none is.",
     "ids[] folder", false, false, MoveNotes},
    {"trash_note", "Move a note to the recoverable trash.", "id", false, true,
     TrashNote},
    {"create_folder",
     "Create an empty folder. Not needed before create_note, which creates the "
     "folders in its name.",
     "name", false, false, CreateFolder},
    {"remove_folder", "Remove a folder that holds nothing.", "id", false, true,
     RemoveFolder},
    {"rename_folder",
     "Rename or move a folder with everything in it, rewriting [[wiki links]]. "
     "`name` is the full new path, like `archive/2026`.",
     "id name", false, false, RenameFolder},
    {"trash_folder",
     "Move a folder and everything in it to the recoverable trash.", "id",
     false, true, TrashFolder},
    {"list_trash",
     "List what is in the trash of this computer, the latest first: its "
     "former path, when it was deleted and the `trash_id` to restore it.",
     "", true, false, ListTrashed},
    {"restore_trashed",
     "Put back what list_trash calls `trash_id`; without it, what was last "
     "moved to the trash on this computer, by you or by the user. Nothing is "
     "replaced: if its name is taken, it gets a number.",
     "trash_id?", false, false, RestoreTrashed},
    {"sync_notes",
     "Synchronize with the user's server now. Success means everything is "
     "synchronized; the lists cover this run only, so changes already moved by "
     "the automatic background sync are not repeated.",
     "", false, false, nullptr},
}};

Json Describe(const Tool& tool) {
  Json properties = Json::object();
  Json required = Json::array();
  std::string_view names = tool.arguments;
  while (!names.empty()) {
    const auto end = std::min(names.find(' '), names.size());
    std::string name(names.substr(0, end));
    names.remove_prefix(std::min(end + 1, names.size()));
    const bool several = name.ends_with("[]");
    if (several) name.resize(name.size() - 2);
    if (name.back() == '?') {
      name.pop_back();
    } else {
      required.push_back(name);
    }
    if (several) {
      properties[name] = {{"type", "array"}, {"items", {{"type", "string"}}}};
      continue;
    }
    properties[name] = {{"type", "string"}};
  }
  return {{"name", tool.name},
          {"description", tool.description},
          {"inputSchema",
           {{"type", "object"},
            {"properties", properties},
            {"required", required}}},
          {"annotations",
           {{"readOnlyHint", tool.read_only},
            {"destructiveHint", tool.destructive},
            {"openWorldHint", false}}}};
}

// Synchronizing is not a change made by the agent.
bool Offered(const Tool& tool, const Options& options) {
  return !options.read_only || tool.read_only || tool.run == nullptr;
}

std::string Instructions(const Options& options) {
  std::string text(kInstructions);
  if (options.read_only) text += kReadOnly;
  if (options.place) text += " " + options.place();
  return text;
}

Json CallTool(Workspace& workspace, const SyncNotes& sync, Options& options,
              const Json& params) {
  const auto name = params.value("name", Json());
  const auto tool =
      std::find_if(kTools.begin(), kTools.end(), [&](const Tool& candidate) {
        return name == candidate.name;
      });
  if (tool == kTools.end()) throw ProtocolError{-32602, "Unknown tool"};
  const auto arguments = params.value("arguments", Json::object());
  if (!arguments.is_object()) {
    throw ProtocolError{-32602, "Arguments must be an object"};
  }
  Json result;
  std::string warning;
  try {
    if (!Offered(*tool, options)) {
      throw std::invalid_argument(
          "This connection is read-only. The user can allow changes by "
          "removing `--read-only` from the configuration of this MCP server.");
    }
    const bool syncs = tool->name == std::string_view("sync_notes");
    if (!syncs && options.warning) warning = options.warning();
    auto data = tool->run ? tool->run(workspace, arguments)
                : syncs   ? SyncNow(sync)
                          : ExportPdf(options, arguments);
    if (tool->run && !tool->read_only && options.after_change) {
      const auto told = options.after_change();
      if (!told.empty()) {
        warning += (warning.empty() ? "" : " ") + told;
        options.after_change = {};
      }
    }
    if (!warning.empty()) data["warning"] = warning;
    Json block;
    if (const auto blob = data.find("blob"); blob != data.end()) {
      const auto type = data.at("mimeType").get<std::string>();
      if (type.starts_with("image/")) {
        block = {{"type", "image"}, {"data", *blob}, {"mimeType", type}};
      } else {
        const Json resource = {
            {"uri", tool->run ? "attachment:" + arguments.value("target", "")
                              : "note:" + arguments.value("id", "") + ".pdf"},
            {"mimeType", type},
            {"blob", *blob}};
        block = {{"type", "resource"}, {"resource", resource}};
      }
      data.erase("blob");
    } else {
      block = {{"type", "text"}, {"text", Dump(data)}};
    }
    result = {{"structuredContent", data}, {"isError", false}};
    result["content"] = Json::array({block});
  } catch (const std::exception& error) {
    std::string text = error.what();
    if (!warning.empty()) text += "\n" + warning;
    result["isError"] = true;
    result["content"] = {{{"type", "text"}, {"text", text}}};
  }
  return result;
}

Json Initialize(const Json& params, const Options& options) {
  const auto requested = params.value("protocolVersion", Json());
  const bool known =
      std::any_of(kLegacy.begin(), kLegacy.end(), [&](const char* version) {
        return requested == version;
      });
  return {{"protocolVersion", known ? requested : Json(kLegacy.front())},
          {"capabilities", {{"tools", Json::object()}}},
          {"serverInfo", Info()},
          {"instructions", Instructions(options)}};
}

Json Dispatch(Workspace& workspace, const SyncNotes& sync, Options& options,
              const std::string& method, const Json& params, bool modern) {
  if (method == "server/discover" && modern) {
    return {{"supportedVersions", {kModern}},
            {"capabilities", {{"tools", Json::object()}}},
            {"instructions", Instructions(options)},
            {"ttlMs", 3600000},
            {"cacheScope", "private"}};
  }
  if (method == "tools/list") {
    Json tools = Json::array();
    for (const auto& tool : kTools) {
      if (Offered(tool, options)) tools.push_back(Describe(tool));
    }
    Json result = {{"tools", tools}};
    if (modern) result.update({{"ttlMs", 3600000}, {"cacheScope", "private"}});
    return result;
  }
  if (method == "tools/call") return CallTool(workspace, sync, options, params);
  if (method == "ping" && !modern) return Json::object();
  throw ProtocolError{-32601, "Method not found"};
}

}  // namespace

std::optional<std::string> Server::Handle(std::string_view message) {
  Json id = nullptr;
  try {
    const auto request = Json::parse(message, nullptr, false);
    if (request.is_discarded()) throw ProtocolError{-32700, "Parse error"};
    if (!request.is_object() || !request.contains("method") ||
        !request["method"].is_string()) {
      throw ProtocolError{-32600, "Invalid request"};
    }
    if (!request.contains("id")) return std::nullopt;
    id = request["id"];
    const auto method = request["method"].get<std::string>();
    const auto params = request.value("params", Json::object());
    if (!params.is_object()) throw ProtocolError{-32602, "Invalid params"};

    Json result;
    const auto meta = params.value("_meta", Json::object());
    const bool modern = meta.is_object() && meta.contains(kVersionKey);
    if (method == "initialize") {
      initialized_ = true;
      result = Initialize(params, options_);
    } else {
      if (modern && meta[kVersionKey] != kModern) {
        throw ProtocolError{
            -32022,
            "Unsupported protocol version",
            {{"supported", {kModern}}, {"requested", meta[kVersionKey]}}};
      }
      if (!modern && !initialized_ && method != "ping") {
        throw ProtocolError{-32602,
                            "Send initialize first, or declare protocol "
                            "version 2026-07-28 in _meta"};
      }
      result = Dispatch(workspace_, sync_, options_, method, params, modern);
      if (modern) {
        result["resultType"] = "complete";
        result["_meta"] = {{"io.modelcontextprotocol/serverInfo", Info()}};
      }
    }
    return Dump({{"jsonrpc", "2.0"}, {"id", id}, {"result", result}});
  } catch (const ProtocolError& error) {
    Json body = {{"code", error.code}, {"message", error.message}};
    if (!error.data.is_null()) body["data"] = error.data;
    return Dump({{"jsonrpc", "2.0"}, {"id", id}, {"error", body}});
  } catch (const std::exception& error) {
    return Dump({{"jsonrpc", "2.0"},
                 {"id", id},
                 {"error", {{"code", -32603}, {"message", error.what()}}}});
  }
}

}  // namespace mandua::mcp
