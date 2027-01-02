#include "android/bridge/notebook.h"

#include <algorithm>
#include <chrono>
#include <fstream>
#include <future>
#include <iterator>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <stdexcept>
#include <utility>

#include <nlohmann/json.hpp>

#include "mandua/about.h"
#include "mandua/commands.h"
#include "mandua/date_picker.h"
#include "mandua/dates.h"
#include "mandua/files.h"
#include "mandua/finder.h"
#include "mandua/format.h"
#include "mandua/fuzzy.h"
#include "mandua/language.h"
#include "mandua/live_view.h"
#include "mandua/markdown.h"
#include "mandua/note_order.h"
#include "mandua/note_tree.h"
#include "mandua/note_versions.h"
#include "mandua/pdf.h"
#include "mandua/places.h"
#include "mandua/recent_notes.h"
#include "mandua/recovery_sheet.h"
#include "mandua/reminders.h"
#include "mandua/settings.h"
#include "mandua/sync/auto_sync.h"
#include "mandua/sync/away.h"
#include "mandua/sync/computer_connection.h"
#include "mandua/sync/devices.h"
#include "mandua/sync/joiner.h"
#include "mandua/sync/setup.h"
#include "mandua/sync/status.h"
#include "mandua/table_form.h"
#include "mandua/task_form.h"
#include "mandua/tasks.h"
#include "mandua/tasks_view.h"
#include "mandua/text.h"
#include "mandua/theme.h"
#include "mandua/trash_period.h"
#include "mandua/trash_view.h"
#include "mandua/wiki_links.h"
#include "mandua/workspace.h"

#include "android/bridge/units.h"

namespace mandua::android {
namespace {

constexpr std::pair<CommandId, markdown::Format> kFormats[] = {
    {CommandId::kText, markdown::Format::kText},
    {CommandId::kTitle, markdown::Format::kTitle},
    {CommandId::kSubtitle, markdown::Format::kSubtitle},
    {CommandId::kSection, markdown::Format::kSection},
    {CommandId::kBold, markdown::Format::kBold},
    {CommandId::kItalic, markdown::Format::kItalic},
    {CommandId::kCode, markdown::Format::kCode},
    {CommandId::kLink, markdown::Format::kLink},
    {CommandId::kBullets, markdown::Format::kBullets},
    {CommandId::kNumbers, markdown::Format::kNumbers},
    {CommandId::kTasks, markdown::Format::kTasks},
    {CommandId::kIndent, markdown::Format::kIndent},
    {CommandId::kOutdent, markdown::Format::kOutdent},
    {CommandId::kQuote, markdown::Format::kQuote},
};

using Json = nlohmann::json;

std::string Text(const Json& json, const char* name) {
  return json.at(name).get<std::string>();
}

std::size_t Number(const Json& json, const char* name) {
  return json.at(name).get<std::size_t>();
}

Json Marked(const MarkedText& text) {
  const Units units(text.text);
  Json marks = Json::array();
  for (const auto& mark : text.marks) {
    marks.push_back({units.FromByte(mark.begin), units.FromByte(mark.end)});
  }
  return {{"text", text.text}, {"marks", marks}};
}

Json Told(const std::optional<markdown::TextEdit>& edit,
          std::string_view source, const Units& units) {
  if (!edit) return nullptr;
  // The selection is in the text as it will be.
  std::string after(source.substr(0, edit->begin));
  after += edit->text;
  after += source.substr(edit->end);
  const Units changed(after);
  return {{"begin", units.FromByte(edit->begin)},
          {"end", units.FromByte(edit->end)},
          {"text", edit->text},
          {"selectionBegin", changed.FromByte(edit->selection_begin)},
          {"selectionEnd", changed.FromByte(edit->selection_end)}};
}

constexpr std::size_t kMostNames = 20;

const char* NameOf(markdown::Kind kind) {
  switch (kind) {
    case markdown::Kind::kParagraph:
      return "paragraph";
    case markdown::Kind::kHeading:
      return "heading";
    case markdown::Kind::kCode:
      return "code";
    case markdown::Kind::kQuote:
      return "quote";
    case markdown::Kind::kList:
      return "list";
    case markdown::Kind::kItem:
      return "item";
    case markdown::Kind::kRule:
      return "rule";
    case markdown::Kind::kTable:
      return "table";
    case markdown::Kind::kRow:
      return "row";
    case markdown::Kind::kCell:
      return "cell";
  }
  return "paragraph";
}

const char* NameOf(markdown::Ink ink) {
  switch (ink) {
    case markdown::Ink::kKeyword:
      return "keyword";
    case markdown::Ink::kString:
      return "string";
    case markdown::Ink::kNumber:
      return "number";
    case markdown::Ink::kComment:
      return "comment";
    case markdown::Ink::kPlain:
      break;
  }
  return "plain";
}

// Leaves out what has its usual value, as most does.
Json Told(const markdown::Span& span) {
  Json told = {{"text", span.text}};
  if (span.bold) told["bold"] = true;
  if (span.italic) told["italic"] = true;
  if (span.strike) told["strike"] = true;
  if (span.done) told["done"] = true;
  if (span.code) told["code"] = true;
  if (span.ink != markdown::Ink::kPlain) told["ink"] = NameOf(span.ink);
  if (!span.link.empty()) told["link"] = span.link;
  if (span.wiki) told["wiki"] = true;
  if (span.missing) told["missing"] = true;
  if (!span.image.empty()) told["image"] = span.image;
  if (span.line_break) told["lineBreak"] = true;
  return told;
}

Json Told(const std::vector<markdown::Block>& blocks, const Units& units) {
  Json all = Json::array();
  for (const auto& block : blocks) {
    Json told = {{"kind", NameOf(block.kind)}};
    if (block.level != 0) told["level"] = block.level;
    if (!block.language.empty()) told["language"] = block.language;
    if (block.ordered) told["ordered"] = true;
    if (block.header) told["header"] = true;
    if (block.side == markdown::Side::kRight) told["side"] = "right";
    if (block.side == markdown::Side::kCentre) told["side"] = "centre";
    if (block.task) told["task"] = *block.task;
    if (block.begin) told["begin"] = units.FromByte(*block.begin);
    if (markdown::IsDiagram(block)) told["diagram"] = markdown::CodeOf(block);
    if (!block.spans.empty()) {
      told["spans"] = Json::array();
      for (const auto& span : block.spans) told["spans"].push_back(Told(span));
    }
    if (!block.children.empty()) told["children"] = Told(block.children, units);
    all.push_back(std::move(told));
  }
  return all;
}

const char* NameOf(sync::AutoState state) {
  switch (state) {
    case sync::AutoState::kOff:
      return "off";
    case sync::AutoState::kIdle:
      return "idle";
    case sync::AutoState::kSyncing:
      return "syncing";
    case sync::AutoState::kFailed:
      return "failed";
  }
  return "off";
}

const char* NameOf(sync::ComputerStep step) {
  switch (step) {
    case sync::ComputerStep::kCode:
      return "scan";
    case sync::ComputerStep::kConfirm:
      return "confirm";
    case sync::ComputerStep::kSend:
      return "send";
    case sync::ComputerStep::kNumber:
      return "number";
    case sync::ComputerStep::kTaken:
      return "taken";
    case sync::ComputerStep::kDone:
      break;
  }
  return "done";
}

const char* NameOf(sync::SetupStep step) {
  switch (step) {
    case sync::SetupStep::kServer:
      return "server";
    case sync::SetupStep::kUnlock:
      return "unlock";
    case sync::SetupStep::kCreate:
      return "create";
    case sync::SetupStep::kRecovery:
      return "recovery";
    case sync::SetupStep::kAway:
      return "away";
    case sync::SetupStep::kDone:
      return "done";
  }
  return "server";
}

Json Told(const Settings& settings) {
  return {{"theme", settings.theme},
          {"light", settings.light_theme},
          {"accent", settings.accent},
          {"livePreview", settings.live_preview},
          {"formatBar", settings.format_bar},
          {"backlinks", settings.backlinks},
          {"autoSync", settings.auto_sync},
          {"reminders", settings.reminders},
          {"language", settings.language},
          {"sort", settings.sort},
          {"startHome", settings.start_home},
          {"autosaveMs", settings.autosave_ms}};
}

// A date goes as `day` and `time`, both empty for none.
std::optional<Due> DueOf(const Json& json) {
  const auto day = ReadDay(json.value("day", std::string()));
  if (!day) return std::nullopt;
  return Due{*day, ReadTime(json.value("time", std::string())),
             ReadReminds(json.value("remind", std::string()))};
}

Json Told(const std::optional<Due>& due) {
  return {{"day", due ? WriteDay(due->day) : ""},
          {"time", due && due->time ? WriteTime(*due->time) : ""},
          {"remind",
           due && !due->reminds.empty() ? WriteReminds(due->reminds) : ""}};
}

const char* NameOf(TaskRow::Kind kind) {
  switch (kind) {
    case TaskRow::Kind::kHeading:
      return "heading";
    case TaskRow::Kind::kTask:
      return "task";
    case TaskRow::Kind::kFold:
      return "fold";
    case TaskRow::Kind::kRemark:
      return "remark";
    case TaskRow::Kind::kMore:
      return "more";
    case TaskRow::Kind::kContinue:
      return "continue";
    case TaskRow::Kind::kNote:
      return "note";
    case TaskRow::Kind::kFind:
      break;
  }
  return "remark";
}

constexpr std::pair<const char*, TaskScope::Kind> kScopes[] = {
    {"home", TaskScope::Kind::kHome},
    {"today", TaskScope::Kind::kToday},
    {"upcoming", TaskScope::Kind::kUpcoming},
    {"note", TaskScope::Kind::kNote},
};

Json Told(const TaskScope& scope) {
  Json told = {{"id", scope.id}};
  for (const auto& [name, kind] : kScopes) {
    if (kind == scope.kind) told["kind"] = name;
  }
  return told;
}

// What the settings of the app offer; the file may have more.
Json Told(const pdf::Format& format) {
  return {{"paper", format.paper},
          {"margin", format.margins.top},
          {"textSize", format.text_size},
          {"pageNumbers", format.footer != ""},
          {"contents", format.contents}};
}

}  // namespace

Appearance LookOf(std::string_view text, const std::set<std::string>& missing) {
  auto view = markdown::ViewLive(text);
  if (!missing.empty()) markdown::MarkMissing(view, text, missing);
  const Units units(text);
  const auto at = [&units](std::size_t byte) {
    return static_cast<std::int32_t>(units.FromByte(byte));
  };
  const auto code = [](const markdown::ByteStyle& style) {
    return static_cast<std::int32_t>(style.look) | (style.bold ? 16 : 0) |
           (style.italic ? 32 : 0) | (style.strike ? 64 : 0) |
           (style.link ? 128 : 0) |
           (static_cast<std::int32_t>(style.ink) << 8) |
           (style.missing ? 1 << 16 : 0);
  };
  Appearance look;
  for (std::size_t begin = 0; begin < view.bytes.size();) {
    const auto what = code(view.bytes[begin]);
    std::size_t end = begin + 1;
    while (end < view.bytes.size() && code(view.bytes[end]) == what) ++end;
    if (what != static_cast<std::int32_t>(markdown::Look::kText)) {
      look.runs.insert(look.runs.end(), {at(begin), at(end), what});
    }
    begin = end;
  }
  for (const auto& glyph : view.glyphs) {
    look.glyphs.insert(look.glyphs.end(),
                       {static_cast<std::int32_t>(glyph.kind), at(glyph.begin),
                        at(glyph.end), at(glyph.lead), glyph.done ? 1 : 0});
  }
  for (const auto& inset : view.insets) {
    look.insets.insert(look.insets.end(),
                       {static_cast<std::int32_t>(inset.kind), at(inset.begin),
                        at(inset.end)});
    look.sources.push_back(
        inset.table ? Told({*inset.table}, Units(inset.source))
                          .at(0)
                          .dump(-1, ' ', false, Json::error_handler_t::replace)
                    : inset.source);
  }
  if (view.dates.empty()) return look;
  const Moment now = Now();
  for (const auto& date : view.dates) {
    const int state = date.done                 ? 3
                      : date.due.day < now.day  ? 2
                      : date.due.day == now.day ? 1
                                                : 0;
    look.dates.insert(look.dates.end(), {at(date.begin), at(date.end), state});
    look.labels.push_back(
        WithRemind(WithRepeat(DateLabel(date.due, now, date.done), date.repeat),
                   date.due));
  }
  return look;
}

bool SynchronizeOnce(const std::filesystem::path& root) {
  const auto job = sync::DeviceJob(root);
  if (!job.ready()) return false;
  job.run({});
  return true;
}

class Notebook::Impl {
 public:
  Impl(const std::filesystem::path& root, Listener listener)
      : root_(root),
        listener_(std::move(listener)),
        workspace_(root),
        visits_(root),
        settings_(LoadSettings(root)),
        board_(workspace_),
        reminders_(workspace_) {}

  ~Impl() {
    // They call this object, so they end before the rest of it.
    away_.reset();
    devices_.reset();
    setup_.reset();
    computer_.reset();
    sync_.reset();
  }

  Impl(const Impl&) = delete;
  Impl& operator=(const Impl&) = delete;

  std::string Call(std::string_view action, std::string_view details) {
    const Json input = Json::parse(details);
    // Names of files may be anything, and are never worth failing for.
    const auto write = [](const Json& answer) {
      return answer.dump(-1, ' ', false, Json::error_handler_t::replace);
    };
    if (const auto simple = OfText().find(action); simple != OfText().end()) {
      return write(simple->second(input));
    }
    const auto found = Actions().find(action);
    if (found == Actions().end()) {
      throw std::invalid_argument("There is no action " + std::string(action));
    }
    const std::lock_guard lock(mutex_);
    return write((this->*found->second)(input));
  }

 private:
  using Action = Json (Impl::*)(const Json&);

  // About a text alone. They do not wait for others, as they answer to keys.
  static const std::map<std::string_view, Json (*)(const Json&)>& OfText() {
    static const std::map<std::string_view, Json (*)(const Json&)> actions = {
        {"format", &Format},       {"newLine", &NewLine},
        {"eraseMark", &EraseMark}, {"styleAt", &StyleAt},
        {"formatsAt", &FormatsAt}, {"linkAt", &LinkAt},
        {"parse", &Parse},         {"taskAt", &TaskAt},
        {"setDate", &SetDate},     {"typedDate", &TypedDate},
        {"tickAt", &TickAt},
    };
    return actions;
  }

  static const std::map<std::string_view, Action>& Actions() {
    static const std::map<std::string_view, Action> actions = {
        // Notes and folders.
        {"tree", &Impl::Tree},
        {"create", &Impl::Create},
        {"createFolder", &Impl::CreateFolder},
        {"duplicate", &Impl::Duplicate},
        {"foldersFor", &Impl::Folders},
        {"moveNotes", &Impl::MoveNotes},
        {"moveBack", &Impl::MoveBack},
        {"versions", &Impl::Versions},
        {"keepVersion", &Impl::KeepVersion},
        {"rename", &Impl::Rename},
        {"renameFolder", &Impl::RenameFolder},
        {"trash", &Impl::Trash},
        {"trashNotes", &Impl::TrashNotes},
        {"trashFolder", &Impl::TrashFolder},
        {"trashRows", &Impl::TrashRows},
        {"trashPeriod", &Impl::TrashPeriod},
        {"keepTrash", &Impl::KeepTrash},
        {"checkTrash", &Impl::CheckTrash},
        {"readTrashed", &Impl::ReadTrashed},
        {"restoreTrashed", &Impl::RestoreTrashed},
        {"eraseTrashed", &Impl::EraseTrashed},
        {"saveCopy", &Impl::SaveCopy},
        {"bringBackCopy", &Impl::BringBackCopy},
        {"find", &Impl::Find},
        {"show", &Impl::Show},
        {"read", &Impl::Read},
        {"save", &Impl::Save},
        {"saveNew", &Impl::SaveNew},
        {"nameLeftNew", &Impl::NameLeftNew},
        {"changed", &Impl::Changed},
        {"attach", &Impl::Attach},
        {"backlinks", &Impl::Backlinks},
        {"openLink", &Impl::OpenLink},
        {"follow", &Impl::Follow},
        {"missingLinks", &Impl::MissingLinks},
        {"takeBackLinked", &Impl::TakeBackLinked},
        {"linkNames", &Impl::LinkNames},
        {"linkedFile", &Impl::FileOf},
        // Tasks, and the home.
        {"tasks", &Impl::Tasks},
        {"showTasks", &Impl::ShowTasks},
        {"fileTask", &Impl::FileTask},
        {"createList", &Impl::CreateList},
        {"tickTask", &Impl::TickTask},
        {"moveTask", &Impl::MoveTask},
        {"addTask", &Impl::AddTask},
        {"undoTask", &Impl::UndoTask},
        {"deleteTask", &Impl::DeleteTask},
        {"foldTasks", &Impl::FoldTasks},
        {"dateForm", &Impl::DateForm},
        {"taskForm", &Impl::OpenTask},
        {"tableForm", &Impl::EditTable},
        {"writeTable", &Impl::WriteTable},
        {"putTable", &Impl::PutTable},
        {"putNewTable", &Impl::PutNewTable},
        {"remind", &Impl::Remind},
        {"remindDone", &Impl::RemindDone},
        {"remindLater", &Impl::RemindLater},
        {"reminded", &Impl::Reminded},
        // The app.
        {"commands", &Impl::Commands},
        {"settings", &Impl::ReadSettings},
        {"changeSettings", &Impl::ChangeSettings},
        {"pdfFormat", &Impl::ReadPdfFormat},
        {"changePdfFormat", &Impl::ChangePdfFormat},
        {"colours", &Impl::ReadColours},
        {"followSystem", &Impl::FollowSystem},
        {"about", &Impl::About},
        // Synchronization.
        {"startSync", &Impl::StartSync},
        {"requestSync", &Impl::RequestSync},
        {"syncState", &Impl::SyncState},
        {"syncTrouble", &Impl::SyncTrouble},
        {"beginInvitation", &Impl::BeginInvitation},
        {"invitation", &Impl::Invitation},
        {"beginDevices", &Impl::BeginDevices},
        {"devices", &Impl::Devices},
        {"renameDevice", &Impl::RenameDevice},
        {"removeDevice", &Impl::RemoveDevice},
        {"leaveDevices", &Impl::LeaveDevices},
        {"endDevices", &Impl::EndDevices},
        {"startFresh", &Impl::StartFresh},
        {"beginSetup", &Impl::BeginSetup},
        {"beginComputer", &Impl::BeginComputer},
        {"takeCode", &Impl::TakeCode},
        {"confirmComputer", &Impl::ConfirmComputer},
        {"setupState", &Impl::SetupState},
        {"join", &Impl::Join},
        {"connect", &Impl::Connect},
        {"unlock", &Impl::Unlock},
        {"createVault", &Impl::CreateVault},
        {"recoverySheet", &Impl::ReadRecoverySheet},
        {"confirmSaved", &Impl::ConfirmSaved},
        {"returnToCode", &Impl::ReturnToCode},
        {"endSetup", &Impl::EndSetup},
        {"chooseInSetup", &Impl::ChooseInSetup},
        {"beginAway", &Impl::BeginAway},
        {"away", &Impl::Away},
        {"chooseAway", &Impl::ChooseAway},
        {"useOwnRelay", &Impl::UseOwnRelay},
        {"endAway", &Impl::EndAway},
        {"awayPage", &Impl::AwayPage},
    };
    return actions;
  }

  Json Tree(const Json& input) {
    auto collapsed = FoldedFolders(root_);
    if (input.contains("collapsed")) {
      collapsed.clear();
      for (const auto& path : input["collapsed"]) {
        collapsed.insert(path.get<std::string>());
      }
    }
    const auto& order = NoteOrderOf(settings_.sort);
    const auto [ids, dates] = workspace_.Listed("", order.order);
    if (input.value("foldAll", false)) collapsed = AllFolders(ids);
    if (const auto reveal = input.value("reveal", std::string());
        !reveal.empty()) {
      RevealPath(collapsed, reveal);
    }
    KeepFoldedFolders(root_, collapsed);
    Json rows = Json::array();
    const auto now = Now();
    for (const auto& row : BuildTree(ids, collapsed, dates)) {
      rows.push_back(
          {{"path", row.path},
           {"name", row.name},
           {"depth", row.depth},
           {"folder", row.folder},
           {"versions",
            row.versions > 0 ? VersionsLabel(row.versions) : std::string()},
           {"age", row.changed ? AgeLabel(*row.changed, now) : std::string()}});
    }
    Json orders = Json::array();
    for (const auto& each : kNoteOrders) {
      orders.push_back({{"key", each.key}, {"title", Tr(each.title)}});
    }
    return {{"rows", rows},
            {"collapsed", collapsed},
            {"sort", order.key},
            {"orders", orders}};
  }

  Json Create(const Json& input) {
    return workspace_.Create(Text(input, "name"));
  }

  Json CreateFolder(const Json& input) {
    return workspace_.CreateFolder(Text(input, "name"));
  }

  Json Duplicate(const Json& input) {
    return workspace_.Duplicate(Text(input, "id"));
  }

  Json Folders(const Json& input) {
    Json folders = Json::array();
    for (const auto& choice : FoldersFor(workspace_.Tree(), Ids(input), "")) {
      folders.push_back({{"path", choice.path}, {"label", choice.label}});
    }
    return folders;
  }

  static std::vector<std::string> Ids(const Json& input) {
    return input.at("ids").get<std::vector<std::string>>();
  }

  Json MoveNotes(const Json& input) {
    moved_ = workspace_.MoveNotes(Ids(input), Text(input, "folder"));
    return TellMove(moved_);
  }

  // Only the last move.
  Json MoveBack(const Json&) {
    return TellMove(workspace_.MoveBack(std::exchange(moved_, {})));
  }

  static Json TellMove(const FolderMove& move) {
    return {{"id", move.notes.empty() ? "" : move.notes.front().second},
            {"relinked", move.relinked.size()},
            {"about", AboutMove(move.notes.size(), move.path)},
            {"moved", std::map<std::string, std::string>(move.notes.begin(),
                                                         move.notes.end())}};
  }

  Json Versions(const Json& input) {
    const auto id = Text(input, "id");
    const auto others = workspace_.OtherVersions(id);
    if (others.empty()) return Json::object();
    const auto [question, details] = AskToKeep(id, others);
    return {{"others", others},
            {"about", TellVersions(others.size() + 1)},
            {"question", question},
            {"details", details}};
  }

  Json KeepVersion(const Json& input) {
    return workspace_.KeepVersion(Text(input, "id"));
  }

  Json Rename(const Json& input) {
    std::vector<std::string> relinked;
    const auto now =
        workspace_.Rename(Text(input, "id"), Text(input, "name"), &relinked);
    return {{"id", now}, {"relinked", relinked.size()}};
  }

  Json RenameFolder(const Json& input) {
    const auto move =
        workspace_.RenameFolder(Text(input, "path"), Text(input, "name"));
    return {{"id", move.path},
            {"relinked", move.relinked.size()},
            {"moved", std::map<std::string, std::string>(move.notes.begin(),
                                                         move.notes.end())}};
  }

  Json Trash(const Json& input) {
    const auto id = Text(input, "id");
    const auto deletion = workspace_.Trash(id);
    if (!deletion) throw std::runtime_error(Tr("{0} does not exist", id));
    return *deletion;
  }

  Json TrashNotes(const Json& input) {
    const auto deletions = workspace_.TrashNotes(Ids(input));
    return {{"deletions", deletions},
            {"about", Trn(deletions.size(), "{0} note moved to the trash",
                          "{0} notes moved to the trash")}};
  }

  Json TrashFolder(const Json& input) {
    return workspace_.TrashFolder(Text(input, "path"));
  }

  static const char* KindName(TrashRow::Kind kind) {
    switch (kind) {
      case TrashRow::Kind::kHeading:
        return "heading";
      case TrashRow::Kind::kNote:
        return "note";
      case TrashRow::Kind::kList:
        return "list";
      case TrashRow::Kind::kFolder:
        return "folder";
      case TrashRow::Kind::kPicture:
        return "picture";
      case TrashRow::Kind::kFile:
        break;
    }
    return "file";
  }

  Json TrashRows(const Json& input) {
    Json rows = Json::array();
    for (const auto& row : mandua::TrashRows(workspace_.InTrash(), Now(),
                                             input.value("query", ""))) {
      rows.push_back({{"kind", KindName(row.kind)},
                      {"title", row.title},
                      {"place", row.place},
                      {"when", row.when},
                      {"id", row.thing.id}});
    }
    return rows;
  }

  Json TrashPeriod(const Json& /*input*/) {
    const auto days = workspace_.TrashDays();
    auto offered = UsualTrashDays();
    // One that was typed goes in its place.
    if (std::find(offered.begin(), offered.end(), days) == offered.end()) {
      offered.push_back(days);
      std::sort(offered.begin(), offered.end());
    }
    // No days, or 0, are for ever.
    Json choices = Json::array();
    for (const auto& one : offered) {
      choices.push_back(
          {{"days", one.value_or(0)}, {"name", TrashDaysName(one)}});
    }
    return {{"days", days.value_or(0)},
            {"choices", std::move(choices)},
            {"about", AboutTrashDays(days)},
            {"notice", workspace_.TrashNotice()}};
  }

  Json KeepTrash(const Json& input) {
    const auto days = input.at("days").get<int>();
    workspace_.SetTrashDays(days == 0 ? std::nullopt : std::optional(days));
    // Marks what is already older, so that it can be told.
    workspace_.CheckTrash();
    return TrashPeriod({});
  }

  Json CheckTrash(const Json& /*input*/) { return workspace_.CheckTrash(); }

  Json ReadTrashed(const Json& input) {
    for (const auto& row : mandua::TrashRows(workspace_.InTrash(), Now())) {
      if (row.thing.id.empty() || row.thing.id != Text(input, "id")) continue;
      std::string about;
      for (const auto& sentence : AboutTrashed(row)) {
        if (!about.empty()) about += " · ";
        about += sentence;
      }
      // The app looks for pictures among the notes, where this one is not.
      const auto text = row.kind == TrashRow::Kind::kPicture
                            ? Literal(row.title)
                            : mandua::ReadTrashed(root_, row);
      return {{"title", row.title}, {"about", about}, {"text", text}};
    }
    return nullptr;
  }

  Json RestoreTrashed(const Json& input) {
    const auto things = workspace_.InTrash();
    std::size_t count = 0;
    std::string message = Tr("It is no longer in the trash");
    std::string path;
    for (const auto& id : input.at("ids")) {
      const auto thing =
          std::find_if(things.begin(), things.end(), [&id](const Trashed& one) {
            return one.id == id.get<std::string>();
          });
      if (thing == things.end()) continue;
      const auto restored = workspace_.RestoreTrashed(thing->id);
      message = AboutRestored(*thing, restored);
      if (!restored) continue;
      ++count;
      path = restored->path;
    }
    if (count > 1) message = Tr("Restored {0}", ThingCount(count));
    return {{"path", path}, {"message", message}};
  }

  Json EraseTrashed(const Json& input) {
    std::size_t count = 0;
    for (const auto& id : input.at("ids")) {
      workspace_.EraseTrashed(id.get<std::string>());
      ++count;
    }
    return Tr("Erased from this phone: {0}", ThingCount(count));
  }

  Json SaveCopy(const Json& input) {
    return mandua::Told(workspace_.SaveCopy(PathFromUtf8(Text(input, "path"))),
                        "");
  }

  Json BringBackCopy(const Json& input) {
    return mandua::Told(
        workspace_.BringBackCopy(PathFromUtf8(Text(input, "path"))));
  }

  Json Find(const Json& input) {
    const auto query = Text(input, "query");
    if (!finder_ || input.value("fresh", false)) {
      visits_.Keep();
      finder_.emplace(workspace_, shown_);
    }
    Json notes = Json::array();
    for (const auto& note : finder_->Find(query)) {
      notes.push_back({{"id", note.id},
                       {"name", Marked(note.name)},
                       {"folder", Marked(note.folder)},
                       {"byText", note.by_text},
                       {"line", Marked(note.line)},
                       {"at", UnitIn(note)}});
    }
    return {{"notes", notes},
            {"exists", query.empty() || finder_->Exists(query)}};
  }

  std::size_t UnitIn(const FoundNote& note) const {
    if (!note.by_text) return 0;
    const auto contents = workspace_.Read(note.id);
    return contents ? Units(*contents).FromByte(note.at) : 0;
  }

  // Which note is on the screen, for those used lately; empty for none.
  Json Show(const Json& input) {
    shown_ = Text(input, "id");
    visits_.Show(shown_);
    return true;
  }

  Json Read(const Json& input) {
    const auto id = Text(input, "id");
    const auto contents = workspace_.Read(id);
    if (!contents) return nullptr;
    const bool text =
        IsValidUtf8(*contents) && contents->find('\0') == std::string::npos;
    return {{"id", id},
            {"text", text ? *contents : std::string()},
            {"readOnly", !text}};
  }

  // The screen keeps what the edit started from: a note may change here at any
  // time, and then has to be told apart from what is on the screen.
  Json Save(const Json& input) {
    const auto result = workspace_.Save(Text(input, "id"), Text(input, "base"),
                                        Text(input, "text"));
    return {{"id", result.id}, {"conflict", result.conflict}};
  }

  // A note that nobody has named; see Workspace::SaveNew().
  Json SaveNew(const Json& input) {
    using Naming = Workspace::Naming;
    const auto id = workspace_.SaveNew(
        Text(input, "folder"), Text(input, "text"),
        input.at("now").get<bool>() ? Naming::kNow : Naming::kWhenFinished);
    return id ? Json(*id) : Json();
  }

  Json NameLeftNew(const Json& /*input*/) { return workspace_.NameLeftNew(); }

  // Something else changed files.
  Json Changed(const Json& /*input*/) {
    workspace_.InvalidateIndex();
    return true;
  }

  Json Attach(const Json& input) {
    std::ifstream file(PathFromUtf8(Text(input, "path")), std::ios::binary);
    if (!file) throw std::runtime_error(Tr("The file cannot be read"));
    std::string bytes;
    // Not whole if it is too large to be accepted anyway.
    std::vector<char> piece(1U << 16U);
    while (file && bytes.size() <= kMaxAttachmentBytes) {
      file.read(piece.data(), static_cast<std::streamsize>(piece.size()));
      bytes.append(piece.data(), static_cast<std::size_t>(file.gcount()));
    }
    return workspace_.Attach(Text(input, "id"), Text(input, "name"), bytes)
        .markdown;
  }

  Json Backlinks(const Json& input) {
    Json all = Json::array();
    for (const auto& link : workspace_.Backlinks(Text(input, "id"))) {
      all.push_back(
          {{"id", link.id}, {"line", link.line}, {"text", link.text}});
    }
    return all;
  }

  Json ToldPlace(const LinkedNote& to) {
    Json told = {{"note", to.id}};
    if (to.at) {
      told["at"] = Units(workspace_.Read(to.id).value_or("")).FromByte(*to.at);
    }
    if (to.created) told["created"] = true;
    return told;
  }

  Json MissingLinks(const Json& input) {
    return workspace_.MissingLinks(Text(input, "from"), Text(input, "text"));
  }

  Json TakeBackLinked(const Json& input) {
    return workspace_.TakeBackLinked(Text(input, "id"));
  }

  Json OpenLink(const Json& input) {
    return ToldPlace(
        workspace_.OpenLink(Text(input, "from"), Text(input, "target")));
  }

  // What a link that is not between brackets leads to.
  Json Follow(const Json& input) {
    const auto from = Text(input, "from");
    const auto target = Text(input, "target");
    if (const auto to = workspace_.FollowLink(from, target)) {
      return ToldPlace(*to);
    }
    auto path = markdown::LinkedPath(from, target);
    if (!path) return {{"address", target}};
    if (path->ends_with(".md")) path->resize(path->size() - 3);
    if (const auto file = LinkedFile(root_, from, target)) {
      return {{"file", file->string()}};
    }
    throw std::runtime_error(Tr("No such note: {0}", *path));
  }

  // The best names for what was typed after `[[`.
  Json LinkNames(const Json& input) {
    auto names = FuzzyFilter(workspace_.LinkNames(Text(input, "from")),
                             Text(input, "query"));
    if (names.size() > kMostNames) names.resize(kMostNames);
    return names;
  }

  Json FileOf(const Json& input) {
    const auto file =
        LinkedFile(root_, Text(input, "from"), Text(input, "target"));
    if (!file) return nullptr;
    return file->string();
  }

  static Json Format(const Json& input) {
    const auto text = Text(input, "text");
    const Units units(text);
    return Told(markdown::ApplyFormat(FormatOf(Text(input, "format")), text,
                                      units.ToByte(Number(input, "begin")),
                                      units.ToByte(Number(input, "end"))),
                text, units);
  }

  // Formats go by the title of their command, as the list of commands is what
  // the screens are made from.
  static markdown::Format FormatOf(std::string_view name) {
    using enum CommandId;
    for (const auto& [command, format] : kFormats) {
      if (CommandTitle(command) == name) return format;
    }
    throw std::invalid_argument("There is no format " + std::string(name));
  }

  static Json NewLine(const Json& input) {
    const auto text = Text(input, "text");
    const Units units(text);
    return Told(
        markdown::ContinueLine(text, units.ToByte(Number(input, "cursor"))),
        text, units);
  }

  static Json EraseMark(const Json& input) {
    const auto text = Text(input, "text");
    const Units units(text);
    return Told(
        markdown::EraseMark(text, units.ToByte(Number(input, "cursor"))), text,
        units);
  }

  // The titles of the commands that are on.
  static Json FormatsAt(const Json& input) {
    static const std::map<markdown::Format, CommandId> commands = {
        {markdown::Format::kBullets, CommandId::kBullets},
        {markdown::Format::kNumbers, CommandId::kNumbers},
        {markdown::Format::kTasks, CommandId::kTasks},
        {markdown::Format::kQuote, CommandId::kQuote},
        {markdown::Format::kBold, CommandId::kBold},
        {markdown::Format::kItalic, CommandId::kItalic},
        {markdown::Format::kCode, CommandId::kCode},
        {markdown::Format::kLink, CommandId::kLink}};
    const auto text = Text(input, "text");
    const Units units(text);
    auto titles = Json::array();
    for (const auto format :
         markdown::FormatsAt(text, markdown::ViewLive(text),
                             units.ToByte(Number(input, "begin")),
                             units.ToByte(Number(input, "end")))) {
      titles.push_back(CommandTitle(commands.at(format)));
    }
    return titles;
  }

  static Json StyleAt(const Json& input) {
    const auto text = Text(input, "text");
    switch (
        markdown::TextStyleAt(text, Units(text).ToByte(Number(input, "at")))) {
      case markdown::Format::kTitle:
        return CommandTitle(CommandId::kTitle);
      case markdown::Format::kSubtitle:
        return CommandTitle(CommandId::kSubtitle);
      case markdown::Format::kSection:
        return CommandTitle(CommandId::kSection);
      default:
        return CommandTitle(CommandId::kText);
    }
  }

  static Json LinkAt(const Json& input) {
    const auto text = Text(input, "text");
    const auto at = Units(text).ToByte(Number(input, "at"));
    auto link = markdown::LinkAt(text, at);
    // The cursor may be just after it.
    if (!link && at > 0) link = markdown::LinkAt(text, at - 1);
    if (!link) return nullptr;
    return {{"target", link->target}, {"wiki", link->wiki}};
  }

  static Json Parse(const Json& input) {
    const auto text = Text(input, "text");
    auto blocks = markdown::Parse(text);
    if (input.contains("missing")) {
      markdown::MarkMissing(blocks,
                            input["missing"].get<std::set<std::string>>());
    }
    return Told(blocks, Units(text));
  }

  // The date of the task on a line, or null if it is not a task.
  static Json TaskAt(const Json& input) {
    const auto text = Text(input, "text");
    const auto at = Units(text).ToByte(Number(input, "at"));
    const auto line =
        1 + static_cast<std::size_t>(std::count(
                text.begin(), text.begin() + static_cast<std::ptrdiff_t>(at),
                '\n'));
    for (const auto& task : TasksIn(text)) {
      if (task.line == line) return Told(task.due);
    }
    return nullptr;
  }

  static Json SetDate(const Json& input) {
    const auto text = Text(input, "text");
    const Units units(text);
    return Told(SetDue(text, units.ToByte(Number(input, "begin")),
                       units.ToByte(Number(input, "end")), DueOf(input)),
                text, units);
  }

  // Ticks the task on a line, or null. `told` is empty unless it repeats.
  static Json TickAt(const Json& input) {
    const auto text = Text(input, "text");
    const Units units(text);
    const Moment now = Now();
    const auto tick =
        mandua::TickTask(text, units.ToByte(Number(input, "at")), now.day);
    if (!tick) return nullptr;
    return {{"edit", Told(tick->edit, text, units)},
            {"told", tick->next ? ComesAgain(*tick->next, now) : ""}};
  }

  // Words at the end of the task on a line that say a date, or null.
  static Json TypedDate(const Json& input) {
    const auto text = Text(input, "text");
    const Units units(text);
    const Moment now = Now();
    const auto typed = FindTypedDue(text, markdown::ViewLive(text),
                                    units.ToByte(Number(input, "at")), now);
    if (!typed) return nullptr;
    return {{"begin", units.FromByte(typed->begin)},
            {"end", units.FromByte(typed->end)},
            {"label", TypedLabel(*typed, now)},
            {"edit", Told(WriteTypedDue(*typed), text, units)}};
  }

  // The tasks that are shown, read again.
  Json Tasks(const Json& /*input*/) {
    board_.Refresh(Now());
    return ToldTasks(true);
  }

  Json ShowTasks(const Json& input) {
    TaskScope scope{TaskScope::Kind::kToday, input.value("id", std::string())};
    for (const auto& [name, kind] : kScopes) {
      if (Text(input, "kind") == name) scope.kind = kind;
    }
    board_.Show(scope, Now());
    return ToldTasks(true);
  }

  Json ToldTasks(bool done) const {
    Json rows = Json::array();
    for (std::size_t i = 0; i < board_.Rows().size(); ++i) {
      const auto& row = board_.Rows()[i];
      const auto& task = row.task.task;
      // The magnifying glass does that, and it is the last one.
      if (row.kind == TaskRow::Kind::kFind) continue;
      rows.push_back({{"kind", NameOf(row.kind)},
                      {"title", row.title},
                      {"when", row.when},
                      {"note", row.note},
                      {"steps", row.steps},
                      {"linked", row.linked},
                      {"overdue", row.overdue},
                      {"open", row.open},
                      {"done", task.done},
                      {"id", row.task.id},
                      {"source", task.source},
                      {"line", task.line},
                      {"files", board_.CanFile(i)},
                      {"date", Told(task.due)}});
    }
    Json entries = Json::array();
    for (const auto& entry : board_.Entries()) {
      entries.push_back(
          {{"scope", Told(entry.scope)},
           {"name", entry.name},
           {"count", entry.count},
           {"list", IsTaskList(entry.scope.id)},
           {"own", entry.scope.id != kInbox && IsTaskList(entry.scope.id)}});
    }
    const auto today = Now().day;
    return {{"rows", rows},
            {"entries", entries},
            {"scope", Told(board_.Scope())},
            {"title", board_.Title()},
            {"count", board_.Count()},
            {"day", WriteDay(today)},
            {"welcome", board_.Scope().kind == TaskScope::Kind::kHome &&
                            sync::OffersSetup(root_)},
            {"found", done}};
  }

  // The row that is meant, unless the view was read again since.
  std::optional<std::size_t> RowOf(const Json& input) const {
    const auto row = Number(input, "row");
    const auto& rows = board_.Rows();
    if (row >= rows.size() || rows[row].kind != TaskRow::Kind::kTask ||
        rows[row].task.task.source != Text(input, "source")) {
      return std::nullopt;
    }
    return row;
  }

  Json TickTask(const Json& input) {
    const auto row = RowOf(input);
    return ToldTasks(row && board_.Tick(*row, Now()));
  }

  Json MoveTask(const Json& input) {
    const auto row = RowOf(input);
    const bool found = row && board_.Move(*row, DueOf(input), Now());
    Json told = ToldTasks(found);
    if (found) told["where"] = board_.Whereabouts(Now());
    return told;
  }

  // To the list with that name, which is made if needed.
  Json FileTask(const Json& input) {
    const auto row = RowOf(input);
    return ToldTasks(row &&
                     board_.File(*row, ListNamed(Text(input, "list")), Now()));
  }

  std::string ListNamed(const std::string& name) const {
    for (const auto& entry : board_.Entries()) {
      if (IsTaskList(entry.scope.id) && entry.name == name) {
        return entry.scope.id;
      }
    }
    return std::string(kInbox) + "/" + name;
  }

  Json CreateList(const Json& input) {
    const auto id = workspace_.CreateTaskList(Text(input, "name"));
    board_.Show({TaskScope::Kind::kNote, id}, Now());
    return ToldTasks(true);
  }

  // `added` is the name of the list, or the note, that it went to.
  Json AddTask(const Json& input) {
    const auto id = board_.Add(Text(input, "text"), Now());
    Json told = ToldTasks(true);
    told["added"] = TaskListName(id);
    told["where"] = board_.Whereabouts(Now());
    return told;
  }

  Json DeleteTask(const Json& input) {
    const auto row = RowOf(input);
    return ToldTasks(row && board_.Delete(*row, Now()));
  }

  Json UndoTask(const Json& /*input*/) { return ToldTasks(board_.Undo(Now())); }

  Json FoldTasks(const Json& /*input*/) {
    board_.Fold(Now());
    return ToldTasks(true);
  }

  // One step of the task that is open, which begins with `open`. It has what is
  // typed in `fields`, and `commit` writes it.
  Json OpenTask(const Json& input) {
    if (input.contains("open")) {
      const auto row = RowOf(input.at("open"));
      auto task = row ? board_.Open(*row) : std::nullopt;
      form_.reset();
      if (!task) return ToldForm("");
      open_in_ = board_.Rows()[*row].task.id;
      form_.emplace(std::move(*task));
    }
    if (!form_) return ToldForm("");
    if (input.contains("fields")) {
      const auto& typed = input.at("fields");
      auto& fields = form_->fields;
      fields.text = Text(typed, "text");
      fields.note = Text(typed, "note");
      fields.add = Text(typed, "add");
      const auto steps = typed.at("steps").get<std::vector<std::string>>();
      // As many as were told, unless it was written meanwhile.
      if (steps.size() == fields.steps.size()) fields.steps = steps;
    }
    std::string lost;
    if (input.contains("choose")) {
      const auto change = form_->Choose(input.at("choose").get<bool>());
      if (change && !WriteOpen(*change)) lost = change->text;
    }
    if (form_ && input.value("commit", false)) lost = Commit();
    if (form_ && input.contains("tick")) {
      WriteOpen({DetailChange::Kind::kTick, "", Number(input, "tick")});
    }
    if (form_ && input.contains("due")) {
      const auto now = board_.Again(open_in_, form_->Seen());
      const auto row = now ? board_.RowOf(open_in_, *now) : std::nullopt;
      if (row) board_.Move(*row, DueOf(input.at("due")), Now());
    }
    if (form_ && !form_->Question()) {
      auto now = board_.Again(open_in_, form_->Seen());
      if (now) {
        // What is still typed finds out by itself what changed.
        if (!form_->Pending()) form_->Adopt(std::move(*now));
      } else {
        if (const auto change = form_->Pending()) lost = change->text;
        form_.reset();
      }
    }
    return ToldForm(lost);
  }

  // Writes all that is typed. Returns what could not be, as the task is gone.
  std::string Commit() {
    while (form_ && !form_->Question()) {
      const auto change = form_->Pending();
      if (!change) break;
      if (!WriteOpen(*change)) return change->text;
    }
    return "";
  }

  // False, and closed, if the task is not there any more.
  bool WriteOpen(const DetailChange& change) {
    const auto outcome = board_.Change(open_in_, form_->Seen(), change, Now());
    if (outcome.kind == DetailOutcome::Kind::kGone) {
      form_.reset();
      return false;
    }
    form_->Take(change, outcome);
    return true;
  }

  Json ToldForm(const std::string& lost) {
    Json told = {{"board", ToldTasks(true)}, {"lost", lost}};
    if (!form_) return told;
    const auto& seen = form_->Seen();
    const auto now = Now();
    Json steps = Json::array();
    for (std::size_t i = 0; i < seen.steps.size(); ++i) {
      const auto& step = seen.steps[i];
      steps.push_back({{"text", form_->fields.steps[i]},
                       {"done", step.done},
                       {"date", step.due ? DateLabel(*step.due, now) : ""}});
    }
    const auto due = DueAt(seen.source, 0);
    told["task"] = {
        {"text", form_->fields.text},
        {"note", form_->fields.note},
        {"add", form_->fields.add},
        {"steps", steps},
        {"more", seen.more},
        {"question", form_->Question().value_or("")},
        {"when", due ? DateLabel(*due, now) : ""},
        {"date", Told(due)},
        {"id", open_in_},
        {"source", seen.source.substr(0, seen.source.find_first_of("\r\n"))},
        {"line", seen.line}};
    return told;
  }

  // One step of the form that asks for a date, which begins with `open`.
  Json DateForm(const Json& input) {
    if (input.contains("open")) {
      const auto before = DueOf(input.at("open"));
      picker_.emplace(Now(), before);
      // Setting only its hour or reminders must not move it to today.
      if (before) picker_->Pick(before->day);
    }
    if (!picker_) throw std::logic_error("No date is being asked for");
    if (input.contains("query")) picker_->SetQuery(Text(input, "query"));
    if (input.contains("time")) picker_->SetTime(Text(input, "time"));
    if (input.contains("toggle")) {
      if (const auto time = ReadTimeField(Text(input, "toggle"), Now())) {
        picker_->ToggleTime(*time);
      }
    }
    if (input.contains("remind")) {
      picker_->ToggleRemind(Number(input, "remind"));
    }
    if (input.contains("add")) {
      picker_->StartAdding();
      picker_->SetCount(Text(input, "add"));
      const auto units = picker_->Units();
      picker_->SetUnit(units.at(Number(input, "unit")));
      picker_->Add();
      picker_->StopAdding();
    }
    if (input.contains("choose")) picker_->Select(Number(input, "choose"));
    if (input.contains("months")) {
      picker_->MoveMonth(input.at("months").get<int>());
    }
    if (input.contains("pick")) {
      if (const auto day = ReadDay(Text(input, "pick"))) picker_->Pick(*day);
    }
    Json choices = Json::array();
    for (const auto& choice : picker_->Choices()) {
      choices.push_back({{"label", choice.label},
                         {"detail", choice.due ? choice.detail : ""}});
    }
    Json days = Json::array();
    for (const Day day : CalendarPage(picker_->Month())) {
      days.push_back({{"day", WriteDay(day)},
                      {"name", LongDay(day)},
                      {"number", static_cast<unsigned>(day.day())},
                      {"within", day.month() == picker_->Month().month()},
                      {"today", day == picker_->Today()},
                      {"chosen", picker_->Chosen() == day}});
    }
    Json weekdays = Json::array();
    for (int i = 0; i < 7; ++i) weekdays.push_back(WeekdayLetters(i));
    Json times = Json::array();
    for (const DayTime time : kUsualTimes) {
      times.push_back({{"time", WriteTime(time)},
                       {"chosen", picker_->ChosenTime() == time}});
    }
    Json reminders = Json::array();
    for (const auto& one : picker_->Reminders()) {
      reminders.push_back({{"label", one.label}, {"chosen", one.chosen}});
    }
    Json units = Json::array();
    for (const RemindUnit unit : picker_->Units()) {
      units.push_back(UnitName(unit));
    }
    const auto answer = picker_->Answer();
    return {{"units", units},
            {"hint", picker_->AddingHint()},
            {"choices", choices},
            {"times", times},
            {"reminders", reminders},
            {"summary", picker_->Summary()},
            {"selected",
             picker_->Listed() ? static_cast<int>(picker_->Selected()) : -1},
            {"month", MonthName(picker_->Month())},
            {"weekdays", weekdays},
            {"days", days},
            {"time", picker_->Time()},
            {"timeIsValid", picker_->TimeIsValid()},
            {"answer", answer ? Told(answer->due) : Json(nullptr)}};
  }

  TableForm& Table() {
    if (!table_) throw std::logic_error("No table is being edited");
    return *table_;
  }

  void StepTable(const Json& step) {
    TableForm& form = Table();
    const auto kind = Text(step, "kind");
    const int by = step.value("by", 0);
    if (kind == "write") {
      form.Write(Text(step, "text"));
    } else if (kind == "go") {
      form.GoTo({Number(step, "row"), Number(step, "column")});
    } else if (kind == "next") {
      form.Next();
    } else if (kind == "addRow") {
      form.AddRow(/*above=*/by < 0);
    } else if (kind == "moveRow") {
      form.MoveRow(by);
    } else if (kind == "deleteRow") {
      form.DeleteRow();
    } else if (kind == "addColumn") {
      form.AddColumn(/*left=*/by < 0);
    } else if (kind == "moveColumn") {
      form.MoveColumn(by);
    } else if (kind == "deleteColumn") {
      form.DeleteColumn();
    } else if (kind == "side") {
      form.SetSide(by < 0   ? markdown::Side::kLeft
                   : by > 0 ? markdown::Side::kRight
                            : markdown::Side::kCentre);
    } else if (kind == "undo") {
      form.Undo();
    } else {
      throw std::invalid_argument("There is no step " + kind);
    }
  }

  // Some steps of the form that edits a table, which begins with the `text` of
  // a note and the place `at` in it.
  Json EditTable(const Json& input) {
    if (input.contains("text")) {
      const auto text = Text(input, "text");
      table_ = TableForm::Open(text, Units(text).ToByte(Number(input, "at")))
                   .value_or(TableForm());
    }
    for (const auto& step : input.at("steps")) StepTable(step);
    const TableForm& form = Table();
    Json names = Json::array();
    Json sides = Json::array();
    for (std::size_t i = 0; i < form.Columns(); ++i) {
      names.push_back(form.NameOf(i));
      sides.push_back(static_cast<int>(form.SideOf(i)));
    }
    Json rows = Json::array();
    for (std::size_t row = 0; row < form.Rows(); ++row) {
      Json cells = Json::array();
      for (std::size_t column = 0; column < form.Columns(); ++column) {
        Json spans = Json::array();
        for (const auto& span : form.Looks({row, column})) {
          spans.push_back(android::Told(span));
        }
        cells.push_back(std::move(spans));
      }
      rows.push_back(std::move(cells));
    }
    const TableForm::Spot at = form.Current();
    return {{"names", names},
            {"sides", sides},
            {"rows", rows},
            {"row", at.row},
            {"column", at.column},
            {"cell", form.Cell(at)},
            {"name", form.NameOf(at)},
            {"size", form.Size()},
            {"hadMore", form.HadMore()},
            {"changed", form.Changed()}};
  }

  // What saving the table does to the text of the open note.
  Json WriteTable(const Json& input) {
    const auto text = Text(input, "text");
    const Units units(text);
    const auto saved =
        Table().Save(text, units.ToByte(Number(input, "cursor")));
    if (!saved) return {{"edit", nullptr}, {"notice", ""}};
    return {{"edit", Told(saved->edit, text, units)},
            {"notice", TableForm::Notice(saved->place)}};
  }

  // Saves it in a note that is not open any more, which may be gone.
  Json PutTable(const Json& input) {
    const auto id = Text(input, "id");
    const auto text = workspace_.Read(id);
    if (!text) {
      workspace_.Save(id, "", Table().Alone());
      return Tr("{0} was deleted. It is back, with your table", id);
    }
    const auto saved = Table().Save(*text, text->size());
    if (saved) {
      std::string changed = *text;
      changed.replace(saved->edit.begin, saved->edit.end - saved->edit.begin,
                      saved->edit.text);
      workspace_.Save(id, *text, changed);
    }
    return Tr("Saved in {0}", id);
  }

  Json PutNewTable(const Json& input) {
    return Tr("Saved in {0}",
              workspace_
                  .SaveNew(Text(input, "folder"), Table().Alone(),
                           Workspace::Naming::kNow)
                  .value_or(""));
  }

  static Instant ThisMinute() {
    return std::chrono::floor<std::chrono::minutes>(
        std::chrono::system_clock::now());
  }

  // What to show and to take away, and when to ask again, in milliseconds.
  Json Remind(const Json& /*input*/) {
    if (!settings_.reminders) {
      return {{"show", Json::array()}, {"remove", reminders_.Stop()}};
    }
    workspace_.InvalidateIndex();
    const auto check = reminders_.Check(ThisMinute());
    Json show = Json::array();
    for (const auto& one : check.show) {
      show.push_back({{"tag", one.tag},
                      {"title", one.title},
                      {"body", one.body},
                      {"alone", one.count == 1}});
    }
    const auto next =
        check.next ? std::chrono::duration_cast<std::chrono::milliseconds>(
                         check.next->time_since_epoch())
                         .count()
                   : 0;
    return {{"show", show}, {"remove", check.remove}, {"next", next}};
  }

  Json RemindDone(const Json& input) {
    return reminders_.Done(Text(input, "tag"), Now().day);
  }

  Json RemindLater(const Json& input) {
    reminders_.Later(Text(input, "tag"), ThisMinute());
    return true;
  }

  // Where the task of a notification is, or null.
  Json Reminded(const Json& input) {
    const auto one = reminders_.Find(Text(input, "tag"));
    if (!one) return nullptr;
    return {{"kind", "task"},
            {"title", ""},
            {"id", one->id},
            {"source", one->task.source},
            {"line", one->task.line}};
  }

  Json Commands(const Json& /*input*/) {
    Json all = Json::array();
    for (const auto& command : kCommands) {
      if (!command.In(App::kPhone)) continue;
      all.push_back(
          {{"title", command.title}, {"keys", CommandKeys(command.id)}});
    }
    return all;
  }

  Json ReadSettings(const Json& /*input*/) { return Told(settings_); }

  // The phone is light or dark now.
  Json FollowSystem(const Json& input) {
    input.at("light").get_to(system_light_);
    ResolveTheme(settings_, system_light_);
    return Told(settings_);
  }

  Json ChangeSettings(const Json& input) {
    // Kept as they are: those of other apps may have changed since.
    settings_ = LoadSettings(root_);
    const auto change = [&input](const char* name, auto& field) {
      if (input.contains(name)) input.at(name).get_to(field);
    };
    change("theme", settings_.theme);
    change("accent", settings_.accent);
    change("livePreview", settings_.live_preview);
    change("formatBar", settings_.format_bar);
    change("backlinks", settings_.backlinks);
    change("autoSync", settings_.auto_sync);
    change("reminders", settings_.reminders);
    change("language", settings_.language);
    change("sort", settings_.sort);
    change("startHome", settings_.start_home);
    ResolveTheme(settings_, system_light_);
    SaveSettings(root_, settings_);
    if (sync_) sync_->SetEnabled(settings_.auto_sync);
    return Told(settings_);
  }

  Json ReadPdfFormat(const Json& /*input*/) {
    return Told(pdf::LoadFormat(root_));
  }

  Json ChangePdfFormat(const Json& input) {
    auto format = pdf::LoadFormat(root_);
    const auto now = Told(format);
    // Only what is another: margins may differ by side, and a footer be a text.
    const auto changes = [&](const char* name) {
      return input.contains(name) && input.at(name) != now.at(name);
    };
    if (changes("paper")) input.at("paper").get_to(format.paper);
    if (changes("margin")) {
      const double all = input.at("margin").get<double>();
      format.margins = {all, all, all, all};
    }
    if (changes("textSize")) input.at("textSize").get_to(format.text_size);
    if (changes("pageNumbers")) {
      format.footer = input.at("pageNumbers").get<bool>()
                          ? std::nullopt
                          : std::optional<std::string>("");
    }
    if (changes("contents")) input.at("contents").get_to(format.contents);
    pdf::SaveFormat(root_, format);
    return Told(format);
  }

  Json ReadColours(const Json& /*input*/) {
    const auto colours = ColoursOf(settings_);
    return {{"sidebar", colours.sidebar},
            {"surface", colours.surface},
            {"raised", colours.raised},
            {"border", colours.border},
            {"text", colours.text},
            {"bright", colours.bright},
            {"muted", colours.muted},
            {"accent", colours.accent},
            {"link", colours.link},
            {"date", colours.date},
            {"overdue", colours.overdue},
            {"selection", colours.selection},
            {"warning", colours.warning},
            {"good", colours.good},
            {"code", colours.code},
            {"codeKeyword", colours.code_keyword},
            {"codeString", colours.code_string},
            {"codeNumber", colours.code_number}};
  }

  Json About(const Json& /*input*/) {
    const auto build = AboutBuild();
    Json libraries = Json::array();
    for (const auto& library : BundledLibraries()) {
      libraries.push_back(library.name + " " + library.version);
    }
    return {{"version", build.version},
            {"commit", build.commit},
            {"author", kAuthor},
            {"made", MadeInParaguay()},
            {"heart", kHeart},
            {"heartColour", kHeartColour},
            {"address", kProjectAddress},
            {"libraries", libraries}};
  }

  Json StartSync(const Json& /*input*/) {
    if (sync_) return false;
    sync_ = std::make_unique<sync::AutoSync>(
        sync::DeviceJob(root_),
        [this](const sync::AutoStatus& status) {
          Heard(status);
        },
        settings_.auto_sync);
    workspace_.OnChange([this] {
      sync_->Changed();
    });
    return true;
  }

  Json RequestSync(const Json& /*input*/) {
    if (!sync_ || !sync::DeviceJob(root_).ready()) return false;
    {
      const std::lock_guard lock(status_mutex_);
      if (status_.refused) return false;
      news_.Ask();
    }
    sync_->Request();
    return true;
  }

  // On the thread that synchronizes, which must not wait for the others.
  void Heard(const sync::AutoStatus& status) {
    {
      const std::lock_guard lock(status_mutex_);
      if (status.progress) {
        progress_ = sync::Describe(status);
      } else {
        progress_.clear();
        status_ = status;
        changed_ = changed_ || sync::ChangedLocalFiles(status.report);
        const auto news = news_.Read(status);
        if (!news.text.empty() || !news.notice.empty()) message_ = news;
        removals_.insert(removals_.end(), news.removals.begin(),
                         news.removals.end());
      }
    }
    listener_("sync");
  }

  Json SyncState(const Json& /*input*/) {
    const bool connected = sync::DeviceJob(root_).ready();
    const std::lock_guard lock(status_mutex_);
    const bool idle = status_.state == sync::AutoState::kIdle;
    constexpr std::string_view ending = ".md";
    Json removals = Json::array();
    for (const auto& removal : std::exchange(removals_, {})) {
      if (!removal.path.ends_with(ending)) continue;
      const auto id =
          removal.path.substr(0, removal.path.size() - ending.size());
      if (const auto taken = sync::TakenAway({removal}, {id})) {
        removals.push_back({{"id", id},
                            {"text", taken->text},
                            {"deletion", removal.deletion}});
      }
    }
    Json state = {{"connected", connected},
                  {"mustConnect", sync::MustConnect(root_)},
                  {"state", NameOf(status_.state)},
                  {"label", connected ? sync::StatusLabel(
                                            status_, settings_.auto_sync,
                                            std::chrono::system_clock::now())
                                      : Tr("Only on this phone")},
                  {"progress", progress_},
                  {"error", status_.error},
                  {"trouble", CountTrouble(status_.report) > 0 ||
                                  status_.state == sync::AutoState::kFailed},
                  {"good", idle && !status_.unsent && settings_.auto_sync &&
                               CountTrouble(status_.report) == 0},
                  {"message", message_.text},
                  {"warning", message_.warning},
                  {"notice", message_.notice},
                  {"changedFiles", changed_},
                  {"removals", removals},
                  {"told", sync::Describe(status_)}};
    // These are told once.
    message_ = {};
    changed_ = false;
    return state;
  }

  Json SyncTrouble(const Json& /*input*/) {
    sync::AutoStatus status;
    {
      const std::lock_guard lock(status_mutex_);
      status = status_;
    }
    const auto trouble =
        sync::Explain(root_, status, std::chrono::system_clock::now());
    if (!trouble) return nullptr;
    Json files = Json::array();
    for (const auto& file : trouble->files) {
      files.push_back({{"name", file.path}, {"reason", file.reason}});
    }
    return {{"title", trouble->title},
            {"text", trouble->text},
            {"files", files},
            {"last", trouble->last},
            {"button", trouble->button},
            {"connect", trouble->action == sync::Trouble::Action::kConnect}};
  }

  Json BeginInvitation(const Json& input) {
    // Waits for the one before, which has answered.
    invitation_.reset();
    invitation_ = std::make_unique<sync::Invitation>(root_, [this] {
      listener_("invitation");
    });
    return Invitation(input);
  }

  Json Invitation(const Json& /*input*/) {
    const auto state =
        invitation_ ? invitation_->State() : sync::InvitationState();
    return {{"busy", state.busy}, {"code", state.code}, {"error", state.error}};
  }

  Json BeginDevices(const Json& input) {
    devices_ = std::make_unique<sync::DeviceList>(root_, [this] {
      listener_("devices");
    });
    return Devices(input);
  }

  static const char* FormName(DeviceForm form) {
    switch (form) {
      case DeviceForm::kPhone:
        return "phone";
      case DeviceForm::kTablet:
        return "tablet";
      case DeviceForm::kComputer:
        break;
    }
    return "computer";
  }

  Json Devices(const Json& /*input*/) {
    const auto state = devices_ ? devices_->State() : sync::DeviceListState();
    const auto now = std::chrono::system_clock::now();
    Json devices = Json::array();
    for (const auto& device : state.devices) {
      devices.push_back(
          {{"id", device.id},
           {"name", device.name},
           {"details", sync::DeviceLabel(device, now)},
           {"form", FormName(device.form)},
           {"removal", device.ours ? Tr(sync::kDepartureQuestion) + "\n\n" +
                                         sync::DepartureHelp(root_)
                                   : sync::RemovalQuestion(device) + "\n\n" +
                                         Tr(sync::kRemovalHelp)},
           {"ours", device.ours}});
    }
    const auto away = sync::AwayChoice(root_).State();
    return {{"busy", state.busy},
            {"away", away.possible ? sync::AwayLabel(away.away) : ""},
            {"current", state.current},
            {"left", state.left},
            {"cannotLeave", state.cannot_leave
                                ? Tr(sync::kLeaveAnywayQuestion) + "\n\n" +
                                      Tr(sync::kLeaveAnywayHelp)
                                : ""},
            {"note", sync::DeviceListNote(state, now)},
            {"wrong", state.unreachable || !state.error.empty()},
            {"devices", devices}};
  }

  Json RenameDevice(const Json& input) {
    if (devices_) devices_->Rename(Text(input, "id"), Text(input, "name"));
    return Devices(input);
  }

  Json RemoveDevice(const Json& input) {
    if (devices_) devices_->Remove(Text(input, "id"));
    return Devices(input);
  }

  Json LeaveDevices(const Json& input) {
    if (devices_) devices_->Leave(input.at("anyway").get<bool>());
    return Devices(input);
  }

  Json EndDevices(const Json& /*input*/) {
    devices_.reset();
    return true;
  }

  Json StartFresh(const Json& /*input*/) {
    settings_.started_fresh = true;
    SaveSettings(root_, settings_);
    return true;
  }

  Json BeginSetup(const Json& /*input*/) {
    EndComputer();
    setup_ = std::make_unique<sync::Setup>(root_, [this] {
      listener_("setup");
    });
    return Told(setup_->State());
  }

  static Json Told(const sync::SetupState& state) {
    const auto text = sync::TextOf(state);
    return {{"step", NameOf(state.step)},
            {"title", text.title},
            {"explanation", text.explanation},
            {"busy", state.busy},
            {"mayLeave", state.may_leave},
            {"mayReturn", state.may_return},
            {"again", state.again},
            {"error", state.error},
            {"recoveryKey", state.recovery_key},
            {"configured", state.configured}};
  }

  static Json Told(const sync::ComputerState& state) {
    const auto text = sync::TextOf(state);
    return {{"step", NameOf(state.step)},
            {"title", text.title},
            {"explanation", text.explanation},
            {"busy", state.busy},
            {"again", state.again},
            {"mayReturn", state.step == sync::ComputerStep::kConfirm ||
                              state.step == sync::ComputerStep::kSend},
            {"error", state.error},
            {"number", state.number},
            {"configured", state.configured}};
  }

  // The other way to connect: to a computer that is beside the phone.
  Json BeginComputer(const Json& /*input*/) {
    setup_.reset();
    EndComputer();
    computer_ = std::make_unique<sync::ComputerConnection>(root_, [this] {
      listener_("setup");
    });
    return Told(computer_->State());
  }

  // Apart, as it may wait for a computer that does not answer.
  void EndComputer() {
    if (!computer_) return;
    ending_ = std::async(std::launch::async,
                         [ended = std::move(computer_)]() mutable {
                           ended.reset();
                         });
  }

  sync::ComputerConnection& Computer() const {
    if (!computer_) throw std::logic_error("Nothing is being set up");
    return *computer_;
  }

  Json TakeCode(const Json& input) {
    Computer().Take(Text(input, "code"));
    return Told(Computer().State());
  }

  Json ConfirmComputer(const Json& /*input*/) {
    Computer().Confirm(CurrentPlaces().device_name);
    return Told(Computer().State());
  }

  // Overloads above are of the file, which this one would hide.
  static Json Told(const Settings& settings) { return android::Told(settings); }
  static Json Told(const std::optional<Due>& due) { return android::Told(due); }
  static Json Told(const TaskScope& scope) { return android::Told(scope); }
  static Json Told(const pdf::Format& format) { return android::Told(format); }
  static Json Told(const std::optional<markdown::TextEdit>& edit,
                   std::string_view source, const Units& units) {
    return android::Told(edit, source, units);
  }
  static Json Told(const std::vector<markdown::Block>& blocks,
                   const Units& units) {
    return android::Told(blocks, units);
  }

  sync::Setup& Ongoing() const {
    if (!setup_) throw std::logic_error("Nothing is being set up");
    return *setup_;
  }

  Json SetupState(const Json& /*input*/) {
    return computer_ ? Told(computer_->State()) : Told(Ongoing().State());
  }

  Json Join(const Json& input) {
    Ongoing().Join(Text(input, "code"));
    return Told(Ongoing().State());
  }

  Json Connect(const Json& input) {
    Ongoing().Connect({Text(input, "url"), Text(input, "token"),
                       input.value("allowHttp", false)});
    return Told(Ongoing().State());
  }

  Json Unlock(const Json& input) {
    Ongoing().Unlock(Text(input, "secret"));
    return Told(Ongoing().State());
  }

  Json CreateVault(const Json& input) {
    Ongoing().Create(Text(input, "passphrase"));
    return Told(Ongoing().State());
  }

  Json ReadRecoverySheet(const Json& /*input*/) {
    const auto sheet = RecoverySheet(Ongoing().State().recovery_key);
    return {{"id", sheet.id}, {"text", sheet.text}};
  }

  Json ConfirmSaved(const Json& /*input*/) {
    Ongoing().ConfirmSaved();
    return Told(Ongoing().State());
  }

  Json ReturnToCode(const Json& /*input*/) {
    if (computer_) {
      computer_->Return();
      return Told(computer_->State());
    }
    Ongoing().Return();
    return Told(Ongoing().State());
  }

  Json ChooseInSetup(const Json& input) {
    Ongoing().Choose(input.at("relay").get<bool>());
    return Told(Ongoing().State());
  }

  Json BeginAway(const Json& input) {
    away_ = std::make_unique<sync::AwayChoice>(root_, [this] {
      listener_("away");
    });
    return Away(input);
  }

  Json Away(const Json& /*input*/) {
    const auto state = away_ ? away_->State() : sync::AwayState();
    std::string text;
    for (const auto& paragraph : sync::AwayExplanation()) {
      text += (text.empty() ? "" : "\n\n") + paragraph;
    }
    return {{"busy", state.busy},
            {"possible", state.possible},
            {"now", sync::AwayLabel(state.away)},
            {"error", state.error},
            {"question", Tr(sync::kAwayQuestion)},
            {"explanation", text}};
  }

  Json ChooseAway(const Json& input) {
    if (away_) {
      away_->Choose(input.at("relay").get<bool>() ? sync::PublicRelays()
                                                  : std::vector<std::string>());
    }
    return Away(input);
  }

  Json UseOwnRelay(const Json& input) {
    if (away_) away_->UseOwn(Text(input, "address"));
    return Away(input);
  }

  Json EndAway(const Json& /*input*/) {
    away_.reset();
    return true;
  }

  Json AwayPage(const Json& /*input*/) { return sync::AwayPage(); }

  Json EndSetup(const Json& /*input*/) {
    setup_.reset();
    EndComputer();
    return true;
  }

  const std::filesystem::path root_;
  const Listener listener_;
  // Held while something is done.
  std::mutex mutex_;
  Workspace workspace_;
  FolderMove moved_;
  NoteVisits visits_;
  std::string shown_;
  Settings settings_;
  bool system_light_ = false;
  std::optional<Finder> finder_;
  TasksView board_;
  Reminders reminders_;
  std::optional<DatePicker> picker_;
  // The task that is open in its place, and its note.
  std::optional<TaskForm> form_;
  std::string open_in_;
  std::optional<TableForm> table_;
  // Held for what the thread that synchronizes also uses.
  std::mutex status_mutex_;
  sync::AutoStatus status_;
  sync::SyncNews news_;
  std::vector<sync::Removal> removals_;
  sync::SyncMessage message_;
  std::string progress_;
  bool changed_ = false;
  std::unique_ptr<sync::AutoSync> sync_;
  std::unique_ptr<sync::DeviceList> devices_;
  std::unique_ptr<sync::AwayChoice> away_;
  std::unique_ptr<sync::Invitation> invitation_;
  std::unique_ptr<sync::Setup> setup_;
  std::unique_ptr<sync::ComputerConnection> computer_;
  std::future<void> ending_;
};

Notebook::Notebook(const std::filesystem::path& root, Listener listener)
    : impl_(std::make_unique<Impl>(root, std::move(listener))) {}

Notebook::~Notebook() = default;

std::string Notebook::Call(std::string_view action, std::string_view details) {
  return impl_->Call(action, details);
}

}  // namespace mandua::android
