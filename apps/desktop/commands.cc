// The command table and what each command does.

#include "mandua/commands.h"

#include <wx/clipbrd.h>
#include <wx/menu.h>

#include <algorithm>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "mandua/files.h"
#include "mandua/finder.h"
#include "mandua/fuzzy.h"
#include "mandua/markdown.h"
#include "mandua/note_names.h"
#include "mandua/note_order.h"
#include "mandua/note_tree.h"
#include "mandua/note_versions.h"
#include "mandua/text.h"

#include "desktop/about_dialog.h"
#include "desktop/board_panel.h"
#include "desktop/date_dialog.h"
#include "desktop/diagram_view.h"
#include "desktop/language.h"
#include "desktop/main_frame.h"
#include "desktop/palette.h"
#include "desktop/settings_dialog.h"
#include "desktop/table_dialog.h"

namespace mandua::gui {
namespace {

// What is highlighted, counted in characters instead of bytes.
std::vector<Span> Characters(const MarkedText& marked) {
  std::vector<Span> marks;
  for (const auto& mark : marked.marks) {
    marks.push_back({Utf(marked.text.substr(0, mark.begin)).size(),
                     Utf(marked.text.substr(0, mark.end)).size()});
  }
  return marks;
}

}  // namespace

wxString MainFrame::Title(const Command& command) {
  return Tr(CommandTitle(command.id));
}

std::span<const MainFrame::Command> MainFrame::Commands() {
  static constexpr Command table[] = {
      {CommandId::kNewNote, "Ctrl+N", "", &MainFrame::NewNoteCommand},
      {CommandId::kNewFolder, "", "", &MainFrame::NewFolderCommand},
      {CommandId::kNewTask, "Alt+N", "", &MainFrame::NewTaskCommand},
      {CommandId::kNewList, "", "", &MainFrame::NewListCommand},
      {CommandId::kSave, "Ctrl+S", "", &MainFrame::SaveCommand},
      {CommandId::kRename, "F2", "", &MainFrame::RenameCommand},
      {CommandId::kMoveToFolder, "", "", &MainFrame::MoveToFolderCommand},
      {CommandId::kDuplicate, "", "", &MainFrame::DuplicateCommand},
      {CommandId::kOtherVersion, "", "", &MainFrame::OtherVersionCommand},
      {CommandId::kKeepVersion, "", "", &MainFrame::KeepVersionCommand},
      {CommandId::kContainingFolder, "Shift+Alt+R", "",
       &MainFrame::ContainingFolderCommand},
      {CommandId::kExportPdf, "", "", &MainFrame::ExportPdfCommand},
      {CommandId::kSaveCopy, "", "", &MainFrame::SaveCopyCommand},
      {CommandId::kBringBackCopy, "", "", &MainFrame::BringBackCopyCommand},
      {CommandId::kTrash, "Ctrl+Shift+D", "", &MainFrame::TrashCommand},
      {CommandId::kRestore, "", "", &MainFrame::RestoreCommand},
      {CommandId::kSync, "", "", &MainFrame::SyncCommand},
      {CommandId::kSetUpSync, "", "", &MainFrame::SetUpSyncCommand},
      {CommandId::kAddDevice, "", "", &MainFrame::AddDeviceCommand},
      {CommandId::kDevices, "", "", &MainFrame::DevicesCommand},
      {CommandId::kCloseTab, "Ctrl+W", "", &MainFrame::CloseTabCommand},
      {CommandId::kCloseOthers, "", "", &MainFrame::CloseOthersCommand},
      {CommandId::kCloseRight, "", "", &MainFrame::CloseRightCommand},
      {CommandId::kCloseAll, "", "Ctrl+K Ctrl+W", &MainFrame::CloseAllCommand},
      {CommandId::kReopen, "Ctrl+Shift+T", "", &MainFrame::ReopenCommand},
      {CommandId::kQuit, "Ctrl+Q", "", &MainFrame::QuitCommand},
      // Editing keys belong to whichever control has the focus, so they are not
      // registered as menu shortcuts.
      {CommandId::kUndo, "", "Ctrl+Z", &MainFrame::UndoCommand},
      {CommandId::kRedo, "", "Ctrl+Y", &MainFrame::RedoCommand},
      {CommandId::kCut, "", "Ctrl+X", &MainFrame::CutCommand},
      {CommandId::kCopy, "", "Ctrl+C", &MainFrame::CopyCommand},
      {CommandId::kPaste, "", "Ctrl+V", &MainFrame::PasteCommand},
      {CommandId::kInsertFile, "", "", &MainFrame::InsertFileCommand},
      {CommandId::kSelectAll, "", "Ctrl+A", &MainFrame::SelectAllCommand},
      {CommandId::kFind, "Ctrl+F", "", &MainFrame::FindCommand},
      {CommandId::kReplace, "Ctrl+H", "", &MainFrame::ReplaceCommand},
      {CommandId::kSearch, "Ctrl+Shift+F", "", &MainFrame::SearchCommand},
      {CommandId::kCopyPath, "", "", &MainFrame::CopyPathCommand},
      {CommandId::kText, "", "Ctrl+T 0",
       &MainFrame::FormatCommand<markdown::Format::kText>},
      {CommandId::kTitle, "", "Ctrl+T 1",
       &MainFrame::FormatCommand<markdown::Format::kTitle>},
      {CommandId::kSubtitle, "", "Ctrl+T 2",
       &MainFrame::FormatCommand<markdown::Format::kSubtitle>},
      {CommandId::kSection, "", "Ctrl+T 3",
       &MainFrame::FormatCommand<markdown::Format::kSection>},
      {CommandId::kBold, "", "Ctrl+T B",
       &MainFrame::FormatCommand<markdown::Format::kBold>},
      {CommandId::kItalic, "", "Ctrl+T I",
       &MainFrame::FormatCommand<markdown::Format::kItalic>},
      {CommandId::kCode, "", "Ctrl+T K",
       &MainFrame::FormatCommand<markdown::Format::kCode>},
      {CommandId::kLink, "", "Ctrl+T W",
       &MainFrame::FormatCommand<markdown::Format::kLink>},
      {CommandId::kBullets, "", "Ctrl+T L",
       &MainFrame::FormatCommand<markdown::Format::kBullets>},
      {CommandId::kNumbers, "", "Ctrl+T N",
       &MainFrame::FormatCommand<markdown::Format::kNumbers>},
      {CommandId::kTasks, "", "Ctrl+T C",
       &MainFrame::FormatCommand<markdown::Format::kTasks>},
      {CommandId::kIndent, "", "Tab",
       &MainFrame::FormatCommand<markdown::Format::kIndent>},
      {CommandId::kOutdent, "", "Shift+Tab",
       &MainFrame::FormatCommand<markdown::Format::kOutdent>},
      {CommandId::kSetDate, "Ctrl+E", "", &MainFrame::SetDateCommand},
      {CommandId::kFileTask, "", "", &MainFrame::FileTaskCommand},
      {CommandId::kDeleteTask, "", "", &MainFrame::DeleteTaskCommand},
      {CommandId::kQuote, "", "Ctrl+T Q",
       &MainFrame::FormatCommand<markdown::Format::kQuote>},
      {CommandId::kTable, "", "Ctrl+T T", &MainFrame::TableCommand},
      {CommandId::kToggleTask, "", "Ctrl+T X", &MainFrame::ToggleTaskCommand},
      {CommandId::kPalette, "Ctrl+Shift+P", "", &MainFrame::PaletteCommand},
      {CommandId::kPreview, "Alt+P", "", &MainFrame::PreviewCommand},
      {CommandId::kSidePreview, "Alt+V", "", &MainFrame::SidePreviewCommand},
      {CommandId::kDiagrams, "", "", &MainFrame::DiagramsCommand},
      {CommandId::kToggleSidebar, "Ctrl+B", "",
       &MainFrame::ToggleSidebarCommand},
      {CommandId::kFocusSidebar, "Ctrl+Shift+E", "",
       &MainFrame::FocusSidebarCommand},
      {CommandId::kCollapseAll, "", "", &MainFrame::CollapseAllCommand},
      {CommandId::kSortNotes, "", "", &MainFrame::SortNotesCommand},
      {CommandId::kBacklinks, "Ctrl+Shift+B", "",
       &MainFrame::ToggleBacklinksCommand},
      {CommandId::kSplitRight, "Ctrl+\\", "", &MainFrame::SplitRightCommand},
      {CommandId::kSplitDown, "", "", &MainFrame::SplitDownCommand},
      {CommandId::kNextPane, "F6", "", &MainFrame::NextPaneCommand},
      {CommandId::kZoomIn, "Ctrl+=", "", &MainFrame::ZoomInCommand},
      {CommandId::kZoomOut, "Ctrl+-", "", &MainFrame::ZoomOutCommand},
      {CommandId::kZoomReset, "Ctrl+0", "", &MainFrame::ZoomResetCommand},
      {CommandId::kLivePreview, "", "", &MainFrame::LivePreviewCommand},
      {CommandId::kFormatBar, "", "", &MainFrame::FormatBarCommand},
      {CommandId::kVim, "", "", &MainFrame::VimCommand},
      {CommandId::kTheme, "", "", &MainFrame::ThemeCommand},
      {CommandId::kSettings, "Ctrl+,", "", &MainFrame::SettingsCommand},
      {CommandId::kQuickOpen, "Ctrl+P", "", &MainFrame::QuickOpenCommand},
      {CommandId::kHome, "Alt+Home", "", &MainFrame::HomeCommand},
      {CommandId::kNotes, "", "", &MainFrame::NotesCommand},
      {CommandId::kTaskLists, "Ctrl+G", "", &MainFrame::TasksCommand},
      {CommandId::kTrashView, "Alt+Delete", "", &MainFrame::TrashViewCommand},
      {CommandId::kFollowLink, "F12", "", &MainFrame::FollowLinkCommand},
      {CommandId::kNextTab, "", "Ctrl+PgDn", &MainFrame::NextTabCommand},
      {CommandId::kPreviousTab, "", "Ctrl+PgUp",
       &MainFrame::PreviousTabCommand},
      {CommandId::kMoveTabLeft, "", "Ctrl+Shift+PgUp",
       &MainFrame::MoveTabLeftCommand},
      {CommandId::kMoveTabRight, "", "Ctrl+Shift+PgDn",
       &MainFrame::MoveTabRightCommand},
      {CommandId::kReveal, "", "", &MainFrame::RevealCommand},
      {CommandId::kAbout, "", "", &MainFrame::AboutCommand},
  };
  static_assert(HasAllCommands(
      [](CommandId id) {
        return std::count_if(std::begin(table), std::end(table),
                             [id](const Command& command) {
                               return command.id == id;
                             });
      },
      App::kDesktop));
  return table;
}

void MainFrame::BuildMenus() {
  auto* bar = new wxMenuBar;
  wxMenu* menu = nullptr;
  ForEachMenu(
      App::kDesktop,
      [&](std::string_view name) {
        menu = new wxMenu;
        bar->Append(menu, Tr(name));
      },
      [&](const CommandInfo* info) {
        // The first command already begins a menu.
        if (menu == nullptr) return;
        if (info == nullptr) {
          menu->AppendSeparator();
          return;
        }
        const Command& command = CommandOf(info->id);
        wxString label =
            info->ticked != nullptr ? Tr(info->ticked) : Title(command);
        if (command.shortcut[0] != '\0') {
          label += wxString("\t") + command.shortcut;
        }
        const auto* item = info->ticked != nullptr
                               ? menu->AppendCheckItem(wxID_ANY, label)
                               : menu->Append(wxID_ANY, label);
        Bind(
            wxEVT_MENU,
            [this, &command](wxCommandEvent&) {
              Run(command);
            },
            item->GetId());
        if (info->ticked == nullptr) return;
        // Asked for whenever the menu opens, however it was changed.
        Bind(
            wxEVT_UPDATE_UI,
            [this, &command](wxUpdateUIEvent& event) {
              event.Check(IsOn(command.id));
            },
            item->GetId());
      });
  SetMenuBar(bar);
}

bool MainFrame::IsOn(CommandId id) const {
  const auto shows = [this](View view) {
    return Current() != nullptr && Current()->Showing() == view;
  };
  switch (id) {
    case CommandId::kPreview:
      return shows(View::kReading);
    case CommandId::kSidePreview:
      return shows(View::kSplit);
    case CommandId::kToggleSidebar:
      return splitter_->IsSplit();
    case CommandId::kBacklinks:
      return settings_.backlinks;
    case CommandId::kLivePreview:
      return settings_.live_preview;
    case CommandId::kFormatBar:
      return settings_.format_bar;
    case CommandId::kVim:
      return settings_.vim_mode;
    case CommandId::kTheme:
      return settings_.light_theme;
    default:
      return false;
  }
}

void MainFrame::Run(const Command& command) {
  // Ctrl+K Ctrl+W may reach the menu shortcut of Ctrl+W.
  const bool chord = chord_;
  chord_ = false;
  if (chord && command.run == &MainFrame::CloseTabCommand) {
    return CloseAllCommand();
  }
  Guard([this, &command] {
    (this->*command.run)();
  });
}

wxString MainFrame::FormatKeys() {
  wxString keys;
  for (const Command& command : Commands()) {
    const wxString shown(command.keys);
    wxString key;
    if (!shown.StartsWith(kFormatChord, &key)) continue;
    if (!keys.empty()) keys += "   ";
    keys += key + " " + Title(command);
  }
  return keys;
}

void MainFrame::RunFormat(int key) {
  for (const Command& command : Commands()) {
    if (key > ' ' && key < WXK_DELETE &&
        wxString(command.keys) ==
            wxString(kFormatChord) + static_cast<char>(key)) {
      return Run(command);
    }
  }
}

void MainFrame::RunTyped(const TypedCommand& typed) {
  if (!typed.argument.empty()) return OpenPalette(Utf(typed.argument));
  Run(CommandOf(typed.id));
}

const MainFrame::Command& MainFrame::CommandOf(CommandId id) {
  const auto commands = Commands();
  return *std::find_if(commands.begin(), commands.end(),
                       [id](const Command& command) {
                         return command.id == id;
                       });
}

const MainFrame::Command* MainFrame::CommandNamed(const wxString& title) {
  for (const Command& command : Commands()) {
    if (Title(command) == title) return &command;
  }
  return nullptr;
}

std::vector<ListItem> MainFrame::CommandItems(const std::string& query) {
  std::vector<std::string> titles;
  for (const Command& command : Commands()) {
    if (command.id != CommandId::kPalette) {
      titles.push_back(mandua::Tr(CommandTitle(command.id)));
    }
  }
  std::vector<ListItem> items;
  for (const auto& title : FuzzyFilter(titles, query)) {
    const Command* command = CommandNamed(Utf(title));
    const char* keys =
        command->shortcut[0] != '\0' ? command->shortcut : command->keys;
    items.push_back(
        {ListItem::Kind::kNote, Utf(title), Utf(title), keys, 0, true});
  }
  return items;
}

// As in VS Code.
bool MainFrame::AsksForCommands(const wxKeyEvent& key) {
  return key.GetKeyCode() == WXK_F1
             ? key.GetModifiers() == wxMOD_NONE
             : key.GetKeyCode() == 'P' &&
                   key.GetModifiers() == (wxMOD_CONTROL | wxMOD_SHIFT);
}

void MainFrame::PaletteCommand() {
  OpenPalette(">");
}

void MainFrame::SaveCommand() {
  if (auto* document = Current()) documents_->Save(*document);
}

void MainFrame::RenameCommand() {
  // In the sidebar, F2 is about the selected folder.
  const ListItem* row = tree_->Current();
  if (tree_->HasFocus() && row != nullptr &&
      row->kind == ListItem::Kind::kFolder) {
    return RenameFolder(row->key.utf8_string());
  }
  if (auto* document = Current()) RenameNote(document->Id());
}

void MainFrame::MoveToFolderCommand() {
  auto ids = ChosenNotes();
  if (auto* document = Current(); ids.empty() && document != nullptr) {
    ids.push_back(document->Id());
  }
  if (!ids.empty()) MoveToFolder(ids);
}

void MainFrame::DuplicateCommand() {
  if (auto* document = Current()) DuplicateNote(document->Id());
}

void MainFrame::OtherVersionCommand() {
  auto* document = Current();
  if (document == nullptr) return;
  const auto others = workspace_.OtherVersions(document->Id());
  if (others.empty()) return Report(Tr("This note has only one version"));
  // With several, each time the next one.
  const auto next =
      std::upper_bound(others.begin(), others.end(), document->Id());
  if (auto* other = OpenNote(next == others.end() ? others.front() : *next)) {
    other->Focus();
  }
}

void MainFrame::KeepVersionCommand() {
  auto* document = Current();
  if (document == nullptr) return;
  const std::string id = document->Id();
  const auto others = workspace_.OtherVersions(id);
  if (others.empty()) return Report(Tr("This note has only one version"));
  if (!documents_->SaveAll()) return;
  const auto [question, details] = AskToKeep(id, others);
  if (!Question(this, Utf(question),
                {Utf(question), Utf(details), '&' + Tr("Keep This Version"),
                 Tr("Cancel")})
           .Ask()) {
    return;
  }
  // It may have changed while it was asked.
  if (!documents_->SaveAll()) return;
  const auto kept = workspace_.KeepVersion(id);
  documents_->Reload();
  if (kept != id) documents_->Open(kept, /*preview=*/false);
  for (const auto& gone : others) {
    auto* tab = documents_->FindNote(gone);
    if (tab != nullptr && gone != kept) documents_->Discard(*tab);
  }
  if (auto* tab = documents_->FindNote(id); tab != nullptr && kept != id) {
    documents_->Discard(*tab);
  }
  RefreshSidebar();
  tree_->Select(Utf(kept));
  Report(Tr("Only one version of {0} is left", Utf(kept)));
}

void MainFrame::TrashCommand() {
  const auto ids = ChosenNotes();
  if (!ids.empty()) return TrashNotes(ids);
  if (auto* document = Current()) TrashNote(document->Id());
}

void MainFrame::RestoreCommand() {
  // It is what the notice offers.
  if (!taken_.empty()) return RestoreTaken();
  const auto restored = workspace_.RestoreLast();
  if (!restored) return Report(Tr("There is nothing to restore"));
  const wxString path = Utf(restored->path);
  // Whatever hides it.
  search_->ChangeValue("");
  RevealPath(collapsed_, restored->path);
  if (!restored->folder) documents_->Open(restored->path, /*preview=*/false);
  RefreshSidebar();
  tree_->Select(
      path, restored->folder ? ListItem::Kind::kFolder : ListItem::Kind::kNote);
  Report(Tr("Restored {0}", path));
}

void MainFrame::CopyPathCommand() {
  if (auto* document = Current()) CopyPath(document->Id());
}

void MainFrame::ContainingFolderCommand() {
  if (auto* document = Current()) ShowNote(document->Id());
}

void MainFrame::AboutCommand() {
  AboutDialog(this).ShowModal();
  if (auto* document = Current()) document->Focus();
}

void MainFrame::CloseTabCommand() {
  if (board_open_ || trash_open_) return LeaveBoard();
  if (auto* document = Current()) documents_->Close(*document);
}

void MainFrame::CloseTabs(const std::vector<Document*>& tabs) {
  for (auto* document : tabs) documents_->Close(*document);
}

void MainFrame::CloseOthersCommand() {
  auto* current = Current();
  if (current == nullptr) return;
  auto tabs = documents_->Pane(*current);
  std::erase(tabs, current);
  CloseTabs(tabs);
}

void MainFrame::CloseRightCommand() {
  auto* current = Current();
  if (current == nullptr) return;
  const auto tabs = documents_->Pane(*current);
  const auto here = std::find(tabs.begin(), tabs.end(), current);
  CloseTabs({here + 1, tabs.end()});
}

void MainFrame::CloseAllCommand() {
  CloseTabs(documents_->All());
}

void MainFrame::ReopenCommand() {
  documents_->Reopen();
}

Document* MainFrame::Editable() {
  auto* document = Current();
  if (document == nullptr || document->Showing() == View::kReading) {
    return nullptr;
  }
  return document;
}

MarkdownView* MainFrame::ActiveReader() {
  auto* document = Current();
  if (document == nullptr || document->Showing() == View::kSource) {
    return nullptr;
  }
  auto* reader = document->Reader();
  const bool active =
      document->Showing() == View::kReading || reader->HasFocus();
  return active ? reader : nullptr;
}

void MainFrame::UndoCommand() {
  if (board_open_) return UndoTask();
  if (auto* document = Editable()) document->Text().Undo();
}

void MainFrame::RedoCommand() {
  if (auto* document = Editable()) document->Text().Redo();
}

void MainFrame::CutCommand() {
  if (auto* document = Editable()) {
    document->Text().Unprotect();
    document->Text().Cut();
  }
}

void MainFrame::CopyCommand() {
  if (auto* reader = ActiveReader()) {
    const wxString selected = reader->SelectionToText();
    if (!selected.empty()) CopyText(selected, Tr("Copied"));
  } else if (auto* document = Current()) {
    document->Text().Copy();
  }
}

void MainFrame::PasteCommand() {
  if (auto* document = Editable()) {
    if (PasteAttachment(*document)) return;
    document->Text().Unprotect();
    document->Text().Paste();
  }
}

void MainFrame::SelectAllCommand() {
  if (auto* reader = ActiveReader()) {
    reader->SelectAll();
  } else if (auto* document = Current()) {
    document->Text().SelectAll();
  }
}

void MainFrame::ShowAs(Document& document, View view) {
  document.SetView(view);
  document.Focus();
  documents_->RepaintTabs();
  UpdateState();
}

void MainFrame::PreviewCommand() {
  if (auto* document = Current()) {
    ShowAs(*document, document->Showing() == View::kSource ? View::kReading
                                                           : View::kSource);
  }
}

void MainFrame::SidePreviewCommand() {
  if (auto* document = Current()) {
    ShowAs(*document,
           document->Showing() == View::kSplit ? View::kSource : View::kSplit);
  }
}

void MainFrame::DiagramsCommand() {
  auto* document = Current();
  if (document == nullptr) return;
  auto diagrams =
      markdown::DiagramsIn(markdown::Parse(document->Text().Bytes()));
  if (diagrams.empty()) return Report(Tr("This note has no diagrams"));
  ShowDiagrams(this, std::move(diagrams), 0);
  document->Focus();
}

void MainFrame::FollowLinkCommand() {
  auto* document = Editable();
  if (document == nullptr) return;
  Editor& editor = document->Text();
  if (const auto target = editor.LinkAt(editor.GetCurrentPos())) {
    Follow(*document, "wiki:" + *target);
  } else {
    Report(Tr("No link at the cursor"));
  }
}

void MainFrame::SetDateCommand() {
  if (board_open_) {
    if (const auto row = board_panel_->Current()) MoveTask(*row);
    return;
  }
  auto* document = Editable();
  if (document == nullptr || document->Session().ReadOnly()) return;
  Editor& editor = document->Text();
  editor.FinishDate();
  const auto answer = DateDialog(this, Now(), editor.DueHere()).Ask();
  if (answer) editor.SetDate(answer->due);
  document->Focus();
}

void MainFrame::TableCommand() {
  auto* document = Editable();
  if (document == nullptr) return;
  EditTable(*document,
            static_cast<std::size_t>(document->Text().GetCurrentPos()));
}

void MainFrame::EditTable(Document& document, std::size_t at) {
  if (document.Session().ReadOnly()) return;
  Editor& editor = document.Text();
  editor.FinishDate();
  // What was written until now does not depend on this.
  documents_->SaveAll();
  auto form = TableForm::Open(editor.Contents(), at).value_or(TableForm());
  const bool save = TableDialog(this, form).Ask();
  document.Focus();
  if (!save) return;
  const auto saved = form.Save(
      editor.Contents(), static_cast<std::size_t>(editor.GetCurrentPos()));
  if (!saved) return;
  editor.ChangeTable(saved->edit);
  if (saved->place == TableForm::Place::kBelow) {
    Report(Tr("The table changed meanwhile. Yours is below it"));
  } else if (saved->place == TableForm::Place::kAtEnd) {
    Report(Tr("The table is gone. Yours is at the end of the note"));
  }
}

void MainFrame::ToggleTaskCommand() {
  auto* document = Editable();
  if (document == nullptr || document->Session().ReadOnly()) return;
  if (!document->Text().ToggleTask()) Report(Tr("No task on this line"));
}

void MainFrame::ToggleBacklinksCommand() {
  settings_.backlinks = !settings_.backlinks;
  ChangeSettings();
}

void MainFrame::FindCommand() {
  OpenFind(/*replacing=*/false);
}

void MainFrame::ReplaceCommand() {
  OpenFind(/*replacing=*/true);
}

void MainFrame::SearchCommand() {
  if (trash_open_) {
    trash_search_->SetFocus();
    return trash_search_->SelectAll();
  }
  LeaveBoard();
  if (!splitter_->IsSplit()) ToggleSidebarCommand();
  workspace_.InvalidateIndex();
  search_->SetFocus();
  search_->SelectAll();
}

void MainFrame::ToggleSidebarCommand() {
  settings_.sidebar_visible = !splitter_->IsSplit();
  // The home has none, so it is that of the notes.
  LeaveHome();
  // The trash is nothing without its list.
  LeaveTrash();
  ArrangeSidebar();
  if (!settings_.sidebar_visible) {
    if (auto* document = Current()) document->Focus();
  }
  UpdateState();
  SaveSettings(root_, settings_);
}

void MainFrame::FocusSidebarCommand() {
  if (!splitter_->IsSplit()) ToggleSidebarCommand();
  (trash_open_ ? trash_list_ : board_open_ ? lists_ : tree_)->SetFocus();
}

void MainFrame::CollapseAllCommand() {
  LeaveBoard();
  search_->ChangeValue("");
  collapsed_ = AllFolders(workspace_.Tree());
  RefreshSidebar();
}

void MainFrame::SortNotesCommand() {
  std::vector<Choice> choices;
  for (const auto& each : kNoteOrders) {
    choices.push_back({Tr(each.title), [this, &each] {
                         SortNotesBy(each);
                       }});
  }
  Popup(choices, static_cast<int>(NoteOrderOf(settings_.sort).order));
}

void MainFrame::SortNotesBy(const NoteOrderChoice& chosen) {
  LeaveBoard();
  const bool in_sight = tree_->InSight();
  settings_.sort = chosen.key;
  SaveSettings(root_, settings_);
  listed_.ids.clear();
  RefreshSidebar();
  if (in_sight) {
    tree_->RevealSelected();
  } else {
    tree_->Scroll(0, 0);
  }
  Report(Tr("Sorted: {0}", Tr(chosen.title)));
}

void MainFrame::SplitRightCommand() {
  documents_->SplitCurrent(DropZone::kRight);
}

void MainFrame::NextPaneCommand() {
  documents_->NextPane();
}

void MainFrame::SplitDownCommand() {
  documents_->SplitCurrent(DropZone::kBottom);
}

void MainFrame::ApplyFormat(markdown::Format format) {
  auto* document = Editable();
  if (document == nullptr) return;
  document->Text().ApplyFormat(format);
  document->Focus();
}

void MainFrame::LivePreviewCommand() {
  settings_.live_preview = !settings_.live_preview;
  ChangeSettings();
  Report(Tr(settings_.live_preview ? Mark("{0} on") : Mark("{0} off"),
            Tr("Live preview")));
}

void MainFrame::FormatBarCommand() {
  settings_.format_bar = !settings_.format_bar;
  ChangeSettings();
}

void MainFrame::VimCommand() {
  settings_.vim_mode = !settings_.vim_mode;
  ChangeSettings();
  Report(Tr(settings_.vim_mode ? Mark("{0} on") : Mark("{0} off"),
            Tr("Vim mode")));
}

void MainFrame::ThemeCommand() {
  ToggleTheme(settings_);
  ChangeSettings();
}

void MainFrame::SettingsCommand() {
  SettingsDialog dialog(
      this, settings_, root_, workspace_,
      [this] {
        Guard([this] {
          ChangeSettings();
        });
      },
      [this](wxWindow* parent) {
        Guard([this, parent] {
          SetUpSync(parent);
        });
      });
  dialog.ShowModal();
  // Fields are read when it closes.
  Guard([this] {
    SaveSettings(root_, settings_);
  });
  if (auto* document = Current()) document->Focus();
}

void MainFrame::QuickOpenCommand() {
  OpenPalette("");
}

void MainFrame::OpenPalette(const wxString& initial) {
  documents_->SaveAll();
  visits_.Keep();
  std::optional<Finder> finder;
  Guard([&] {
    finder.emplace(workspace_, Current() ? Current()->Id() : std::string());
  });
  if (!finder) return;
  bool commands = false;
  const auto provide = [&](const wxString& query) {
    commands = query.StartsWith(">");
    if (commands) return CommandItems(query.Mid(1).utf8_string());
    std::vector<ListItem> items;
    std::vector<FoundNote> found;
    Guard([&] {
      found = finder->Find(query.utf8_string());
    });
    bool by_text = false;
    std::vector<std::string> ids;
    ids.reserve(found.size());
    for (const auto& note : found) ids.push_back(note.id);
    // Those found by name have their folder beside them.
    const auto names = NamesApart(ids);
    for (std::size_t i = 0; i < found.size(); ++i) {
      const FoundNote& note = found[i];
      if (note.by_text && !std::exchange(by_text, true)) {
        items.push_back({ListItem::Kind::kHeading, "", Tr("In the text"), ""});
      }
      ListItem item;
      item.key = Utf(note.id);
      item.label = Utf(note.name.text);
      item.marks = Characters(note.name);
      if (note.by_text) {
        item.label = Utf(names[i]);
        item.line = Utf(note.line.text);
        item.line.Replace("\t", " ");
        item.line_marks = Characters(note.line);
        item.at = note.at;
      } else {
        item.detail = Utf(note.folder.text);
      }
      items.push_back(std::move(item));
    }
    if (!finder->Exists(query.utf8_string()) &&
        !query.Strip(wxString::both).empty()) {
      items.push_back({ListItem::Kind::kCreate, query,
                       Tr("Create \"{0}\"", query), "", 0, true});
    }
    return items;
  };
  Palette palette(
      this, Tr("Find or create a note, or type > for commands"), provide,
      initial,
      Palette::Preview{root_, settings_,
                       [this](MarkdownView& view, const ListItem& item) {
                         Peek(view, item);
                       }});
  palette.ContinueTyping();
  // The key of what is shown closes it, and the other one goes there.
  palette.SwitchWith([](const wxKeyEvent& key,
                        const wxString& query) -> std::optional<wxString> {
    const bool to_commands = AsksForCommands(key);
    const bool to_notes =
        key.GetKeyCode() == 'P' && key.GetModifiers() == wxMOD_CONTROL;
    if (!to_commands && !to_notes) return std::nullopt;
    if (to_commands == query.StartsWith(">")) return query;
    return to_commands ? wxString(">") : wxString();
  });
  const auto choice = palette.Choose();
  if (!choice) return;
  if (commands) {
    if (const Command* command = CommandNamed(choice->key)) Run(*command);
  } else if (choice->kind == ListItem::Kind::kCreate) {
    CreateNote(choice->key.utf8_string());
  } else if (auto* document = OpenNote(choice->key.utf8_string());
             document != nullptr && choice->at) {
    document->GoTo(*choice->at);
  }
  // It was chosen, however soon it is left.
  if (!commands) visits_.Keep();
}

// Shows the note selected in the finder.
void MainFrame::Peek(MarkdownView& view, const ListItem& item) {
  std::string source;
  if (item.kind == ListItem::Kind::kNote && !item.key.empty()) {
    Guard([&] {
      const auto contents =
          workspace_.Read(item.key.utf8_string()).value_or(std::string());
      source = IsValidUtf8(contents)
                   ? PreviewSource(contents, item.at.value_or(0))
                   : mandua::Tr("*This file is not UTF-8 text.*");
    });
  }
  view.Render(item.key.utf8_string(), source, Px(this, 18));
}

void MainFrame::NextTabCommand() {
  documents_->Step(1);
}

void MainFrame::PreviousTabCommand() {
  documents_->Step(-1);
}

void MainFrame::RevealCommand() {
  auto* document = Current();
  if (document == nullptr) return;
  const std::string& id = document->Id();
  RevealPath(collapsed_, id);
  search_->ChangeValue("");
  RefreshSidebar();
  FocusSidebarCommand();
}

void MainFrame::CopyPath(const std::string& id) {
  const auto path = HostPath(root_, PathFromUtf8(id + ".md"));
  CopyText(Utf(path.string()), Tr("Path copied"));
}

void MainFrame::CopyText(const wxString& text, const wxString& message) {
  if (wxTheClipboard->Open()) {
    wxTheClipboard->SetData(new wxTextDataObject(text));
    wxTheClipboard->Close();
    Report(message);
  }
}

}  // namespace mandua::gui
