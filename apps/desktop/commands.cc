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
#include "mandua/note_tree.h"
#include "mandua/text.h"

#include "desktop/about_dialog.h"
#include "desktop/diagram_view.h"
#include "desktop/main_frame.h"
#include "desktop/palette.h"
#include "desktop/settings_dialog.h"

namespace mandua::gui {
namespace {

wxString Utf(const std::string& text) {
  return wxString::FromUTF8(text.data(), text.size());
}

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
  return Utf(std::string(CommandTitle(*command.id)));
}

std::span<const MainFrame::Command> MainFrame::Commands() {
  static constexpr Command table[] = {
      {"&File", CommandId::kNewNote, "Ctrl+N", "", &MainFrame::NewNoteCommand},
      {"&File", CommandId::kNewFolder, "", "", &MainFrame::NewFolderCommand},
      {"&File", CommandId::kSave, "Ctrl+S", "", &MainFrame::SaveCommand},
      {"&File", CommandId::kRename, "F2", "", &MainFrame::RenameCommand},
      {"&File", CommandId::kDuplicate, "", "", &MainFrame::DuplicateCommand},
      {"&File", CommandId::kContainingFolder, "Shift+Alt+R", "",
       &MainFrame::ContainingFolderCommand},
      {"&File", CommandId::kTrash, "Ctrl+Shift+D", "",
       &MainFrame::TrashCommand},
      {"&File", CommandId::kSync, "", "", &MainFrame::SyncCommand},
      {"&File", CommandId::kSetUpSync, "", "", &MainFrame::SetUpSyncCommand},
      {"&File", CommandId::kAddDevice, "", "", &MainFrame::AddDeviceCommand},
      {"&File", std::nullopt, "", "", nullptr},
      {"&File", CommandId::kCloseTab, "Ctrl+W", "",
       &MainFrame::CloseTabCommand},
      {"&File", CommandId::kCloseOthers, "", "",
       &MainFrame::CloseOthersCommand},
      {"&File", CommandId::kCloseRight, "", "", &MainFrame::CloseRightCommand},
      {"&File", CommandId::kCloseAll, "", "Ctrl+K Ctrl+W",
       &MainFrame::CloseAllCommand},
      {"&File", CommandId::kReopen, "Ctrl+Shift+T", "",
       &MainFrame::ReopenCommand},
      {"&File", std::nullopt, "", "", nullptr},
      {"&File", CommandId::kQuit, "Ctrl+Q", "", &MainFrame::QuitCommand},
      // Editing keys belong to whichever control has the focus, so they are not
      // registered as menu shortcuts.
      {"&Edit", CommandId::kUndo, "", "Ctrl+Z", &MainFrame::UndoCommand},
      {"&Edit", CommandId::kRedo, "", "Ctrl+Y", &MainFrame::RedoCommand},
      {"&Edit", std::nullopt, "", "", nullptr},
      {"&Edit", CommandId::kCut, "", "Ctrl+X", &MainFrame::CutCommand},
      {"&Edit", CommandId::kCopy, "", "Ctrl+C", &MainFrame::CopyCommand},
      {"&Edit", CommandId::kPaste, "", "Ctrl+V", &MainFrame::PasteCommand},
      {"&Edit", CommandId::kInsertFile, "", "", &MainFrame::InsertFileCommand},
      {"&Edit", CommandId::kSelectAll, "", "Ctrl+A",
       &MainFrame::SelectAllCommand},
      {"&Edit", std::nullopt, "", "", nullptr},
      {"&Edit", CommandId::kFind, "Ctrl+F", "", &MainFrame::FindCommand},
      {"&Edit", CommandId::kSearch, "Ctrl+Shift+F", "",
       &MainFrame::SearchCommand},
      {"&Edit", CommandId::kCopyPath, "", "", &MainFrame::CopyPathCommand},
      {"F&ormat", CommandId::kText, "", "",
       &MainFrame::FormatCommand<markdown::Format::kText>},
      {"F&ormat", CommandId::kTitle, "", "",
       &MainFrame::FormatCommand<markdown::Format::kTitle>},
      {"F&ormat", CommandId::kSubtitle, "", "",
       &MainFrame::FormatCommand<markdown::Format::kSubtitle>},
      {"F&ormat", CommandId::kSection, "", "",
       &MainFrame::FormatCommand<markdown::Format::kSection>},
      {"F&ormat", std::nullopt, "", "", nullptr},
      {"F&ormat", CommandId::kBold, "", "",
       &MainFrame::FormatCommand<markdown::Format::kBold>},
      {"F&ormat", CommandId::kItalic, "", "",
       &MainFrame::FormatCommand<markdown::Format::kItalic>},
      {"F&ormat", CommandId::kCode, "", "",
       &MainFrame::FormatCommand<markdown::Format::kCode>},
      {"F&ormat", CommandId::kLink, "", "",
       &MainFrame::FormatCommand<markdown::Format::kLink>},
      {"F&ormat", std::nullopt, "", "", nullptr},
      {"F&ormat", CommandId::kBullets, "", "",
       &MainFrame::FormatCommand<markdown::Format::kBullets>},
      {"F&ormat", CommandId::kNumbers, "", "",
       &MainFrame::FormatCommand<markdown::Format::kNumbers>},
      {"F&ormat", CommandId::kTasks, "", "",
       &MainFrame::FormatCommand<markdown::Format::kTasks>},
      {"F&ormat", CommandId::kQuote, "", "",
       &MainFrame::FormatCommand<markdown::Format::kQuote>},
      {"&View", CommandId::kPalette, "Ctrl+Shift+P", "",
       &MainFrame::PaletteCommand},
      {"&View", std::nullopt, "", "", nullptr},
      {"&View", CommandId::kPreview, "Ctrl+Shift+V", "",
       &MainFrame::PreviewCommand},
      {"&View", CommandId::kSidePreview, "", "Ctrl+K V",
       &MainFrame::SidePreviewCommand},
      {"&View", CommandId::kDiagrams, "", "", &MainFrame::DiagramsCommand},
      {"&View", std::nullopt, "", "", nullptr},
      {"&View", CommandId::kToggleSidebar, "Ctrl+B", "",
       &MainFrame::ToggleSidebarCommand},
      {"&View", CommandId::kFocusSidebar, "Ctrl+Shift+E", "",
       &MainFrame::FocusSidebarCommand},
      {"&View", CommandId::kBacklinks, "Ctrl+Shift+B", "",
       &MainFrame::ToggleBacklinksCommand},
      {"&View", CommandId::kSplitRight, "Ctrl+\\", "",
       &MainFrame::SplitRightCommand},
      {"&View", CommandId::kSplitDown, "", "", &MainFrame::SplitDownCommand},
      {"&View", CommandId::kNextPane, "F6", "", &MainFrame::NextPaneCommand},
      {"&View", std::nullopt, "", "", nullptr},
      {"&View", CommandId::kZoomIn, "Ctrl+=", "", &MainFrame::ZoomInCommand},
      {"&View", CommandId::kZoomOut, "Ctrl+-", "", &MainFrame::ZoomOutCommand},
      {"&View", CommandId::kZoomReset, "Ctrl+0", "",
       &MainFrame::ZoomResetCommand},
      {"&View", std::nullopt, "", "", nullptr},
      {"&View", CommandId::kLivePreview, "", "",
       &MainFrame::LivePreviewCommand},
      {"&View", CommandId::kFormatBar, "", "", &MainFrame::FormatBarCommand},
      {"&View", CommandId::kVim, "", "", &MainFrame::VimCommand},
      {"&View", CommandId::kTheme, "", "", &MainFrame::ThemeCommand},
      {"&View", CommandId::kSettings, "Ctrl+,", "",
       &MainFrame::SettingsCommand},
      {"&Go", CommandId::kQuickOpen, "Ctrl+P", "",
       &MainFrame::QuickOpenCommand},
      {"&Go", CommandId::kFollowLink, "F12", "", &MainFrame::FollowLinkCommand},
      {"&Go", CommandId::kNextTab, "", "Ctrl+Tab", &MainFrame::NextTabCommand},
      {"&Go", CommandId::kPreviousTab, "", "Ctrl+Shift+Tab",
       &MainFrame::PreviousTabCommand},
      {"&Go", CommandId::kReveal, "", "", &MainFrame::RevealCommand},
      {"&Help", CommandId::kAbout, "", "", &MainFrame::AboutCommand},
  };
  static_assert(HasAllCommands(
      [](CommandId id) {
        return std::count_if(std::begin(table), std::end(table),
                             [id](const Command& command) {
                               return command.id == id;
                             });
      },
      &CommandInfo::not_on_desktop));
  return table;
}

void MainFrame::BuildMenus() {
  auto* bar = new wxMenuBar;
  wxMenu* menu = nullptr;
  std::string name;
  int id = wxID_HIGHEST;
  for (const Command& command : Commands()) {
    if (name != command.menu) {
      name = command.menu;
      menu = new wxMenu;
      bar->Append(menu, name);
    }
    if (!command.id) {
      menu->AppendSeparator();
      continue;
    }
    wxString label = Title(command);
    if (command.shortcut[0] != '\0') label += wxString("\t") + command.shortcut;
    menu->Append(++id, label);
    Bind(
        wxEVT_MENU,
        [this, &command](wxCommandEvent&) {
          Run(command);
        },
        id);
  }
  SetMenuBar(bar);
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

const MainFrame::Command* MainFrame::CommandNamed(const wxString& title) {
  for (const Command& command : Commands()) {
    if (command.id && Title(command) == title) return &command;
  }
  return nullptr;
}

std::vector<ListItem> MainFrame::CommandItems(const std::string& query) {
  std::vector<std::string> titles;
  for (const Command& command : Commands()) {
    if (command.id && command.id != CommandId::kPalette) {
      titles.emplace_back(CommandTitle(*command.id));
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

void MainFrame::DuplicateCommand() {
  if (auto* document = Current()) DuplicateNote(document->Id());
}

void MainFrame::TrashCommand() {
  if (auto* document = Current()) TrashNote(document->Id());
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
  if (auto* document = Editable()) document->Text().Undo();
}

void MainFrame::RedoCommand() {
  if (auto* document = Editable()) document->Text().Redo();
}

void MainFrame::CutCommand() {
  if (auto* document = Editable()) document->Text().Cut();
}

void MainFrame::CopyCommand() {
  if (auto* reader = ActiveReader()) {
    const wxString selected = reader->SelectionToText();
    if (!selected.empty()) CopyText(selected, "Copied");
  } else if (auto* document = Current()) {
    document->Text().Copy();
  }
}

void MainFrame::PasteCommand() {
  if (auto* document = Editable()) {
    if (!PasteAttachment(*document)) document->Text().Paste();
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
  if (diagrams.empty()) return Report("This note has no diagrams");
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
    Report("No link at the cursor");
  }
}

void MainFrame::ToggleBacklinksCommand() {
  settings_.backlinks = !settings_.backlinks;
  ChangeSettings();
}

void MainFrame::FindCommand() {
  auto* document = Current();
  if (document == nullptr) return;
  // Matches are found and highlighted in the source.
  if (document->Showing() == View::kReading) ShowAs(*document, View::kSource);
  const wxString selected = document->Text().GetSelectedText();
  find_bar_->Show();
  content_->Layout();
  if (!selected.empty() && !selected.Contains("\n")) {
    find_->ChangeValue(selected);
  }
  find_->SetFocus();
  find_->SelectAll();
}

void MainFrame::SearchCommand() {
  if (!splitter_->IsSplit()) ToggleSidebarCommand();
  workspace_.InvalidateIndex();
  search_->SetFocus();
  search_->SelectAll();
}

void MainFrame::ToggleSidebarCommand() {
  settings_.sidebar_visible = !splitter_->IsSplit();
  if (splitter_->IsSplit()) {
    settings_.sidebar_width = Dip(this, splitter_->GetSashPosition());
    splitter_->Unsplit(sidebar_);
    if (auto* document = Current()) document->Focus();
  } else {
    sidebar_->Show();
    splitter_->SplitVertically(sidebar_, content_,
                               Px(this, settings_.sidebar_width));
  }
  SaveSettings(root_, settings_);
}

void MainFrame::FocusSidebarCommand() {
  if (!splitter_->IsSplit()) ToggleSidebarCommand();
  tree_->SetFocus();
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
  Report(settings_.live_preview ? "Live preview on" : "Live preview off");
}

void MainFrame::FormatBarCommand() {
  settings_.format_bar = !settings_.format_bar;
  ChangeSettings();
}

void MainFrame::VimCommand() {
  settings_.vim_mode = !settings_.vim_mode;
  ChangeSettings();
  Report(settings_.vim_mode ? "Vim mode on" : "Vim mode off");
}

void MainFrame::ThemeCommand() {
  settings_.light_theme = !settings_.light_theme;
  ChangeSettings();
}

void MainFrame::SettingsCommand() {
  SettingsDialog dialog(
      this, settings_,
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
    for (const auto& note : found) {
      if (note.by_text && !std::exchange(by_text, true)) {
        items.push_back({ListItem::Kind::kHeading, "", "In the text", ""});
      }
      ListItem item;
      item.key = Utf(note.id);
      item.label = Utf(note.name.text);
      item.marks = Characters(note.name);
      if (note.by_text) {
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
                       "Create \"" + query + "\"", "", 0, true});
    }
    return items;
  };
  Palette palette(
      this, "Find or create a note, or type > for commands", provide, initial,
      Palette::Preview{root_, settings_,
                       [this](MarkdownView& view, const ListItem& item) {
                         Peek(view, item);
                       }});
  palette.ContinueTyping();
  const auto choice = palette.Choose();
  if (!choice) return;
  if (commands) {
    if (const Command* command = CommandNamed(choice->key)) Run(*command);
  } else if (choice->kind == ListItem::Kind::kCreate) {
    CreateNote(choice->key.utf8_string());
  } else if (auto* document = OpenNote(choice->key.utf8_string());
             document != nullptr && choice->at) {
    document->Text().Uncover(*choice->at);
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
                   : "*This file is not UTF-8 text.*";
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
  CopyText(Utf(path.string()), "Path copied");
}

void MainFrame::CopyText(const wxString& text, const wxString& message) {
  if (wxTheClipboard->Open()) {
    wxTheClipboard->SetData(new wxTextDataObject(text));
    wxTheClipboard->Close();
    Report(message);
  }
}

}  // namespace mandua::gui
