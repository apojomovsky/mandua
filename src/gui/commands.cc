// The command table and what each command does.

#include <wx/clipbrd.h>
#include <wx/menu.h>

#include <algorithm>
#include <string>
#include <vector>

#include "gui/about_dialog.h"
#include "gui/main_frame.h"
#include "gui/palette.h"
#include "gui/settings_dialog.h"
#include "mandua/files.h"
#include "mandua/note_tree.h"

namespace mandua::gui {
namespace {

wxString Utf(const std::string& text) {
  return wxString::FromUTF8(text.data(), text.size());
}

}  // namespace

const std::vector<MainFrame::Command>& MainFrame::Commands() {
  static const std::vector<Command> commands = {
      {"&File", "New Note", "Ctrl+N", "", &MainFrame::NewNoteCommand},
      {"&File", "New Folder", "", "", &MainFrame::NewFolderCommand},
      {"&File", "Save", "Ctrl+S", "", &MainFrame::SaveCommand},
      {"&File", "Rename Note", "F2", "", &MainFrame::RenameCommand},
      {"&File", "Duplicate Note", "", "", &MainFrame::DuplicateCommand},
      {"&File", "Open Containing Folder", "Shift+Alt+R", "",
       &MainFrame::ContainingFolderCommand},
      {"&File", "Move to Trash", "Ctrl+Shift+D", "", &MainFrame::TrashCommand},
      {"&File", "Sync Now", "", "", &MainFrame::SyncCommand},
      {"&File", "Set Up Sync...", "", "", &MainFrame::SetUpSyncCommand},
      {"&File", nullptr, "", "", nullptr},
      {"&File", "Close Tab", "Ctrl+W", "", &MainFrame::CloseTabCommand},
      {"&File", "Close Other Tabs", "", "", &MainFrame::CloseOthersCommand},
      {"&File", "Close Tabs to the Right", "", "",
       &MainFrame::CloseRightCommand},
      {"&File", "Close All Tabs", "", "Ctrl+K Ctrl+W",
       &MainFrame::CloseAllCommand},
      {"&File", "Reopen Closed Tab", "Ctrl+Shift+T", "",
       &MainFrame::ReopenCommand},
      {"&File", nullptr, "", "", nullptr},
      {"&File", "Quit", "Ctrl+Q", "", &MainFrame::QuitCommand},
      // Editing keys belong to whichever control has the focus, so they are not
      // registered as menu shortcuts.
      {"&Edit", "Undo", "", "Ctrl+Z", &MainFrame::UndoCommand},
      {"&Edit", "Redo", "", "Ctrl+Y", &MainFrame::RedoCommand},
      {"&Edit", nullptr, "", "", nullptr},
      {"&Edit", "Cut", "", "Ctrl+X", &MainFrame::CutCommand},
      {"&Edit", "Copy", "", "Ctrl+C", &MainFrame::CopyCommand},
      {"&Edit", "Paste", "", "Ctrl+V", &MainFrame::PasteCommand},
      {"&Edit", "Insert File...", "", "", &MainFrame::InsertFileCommand},
      {"&Edit", "Select All", "", "Ctrl+A", &MainFrame::SelectAllCommand},
      {"&Edit", nullptr, "", "", nullptr},
      {"&Edit", "Find in Note", "Ctrl+F", "", &MainFrame::FindCommand},
      {"&Edit", "Search All Notes", "Ctrl+Shift+F", "",
       &MainFrame::SearchCommand},
      {"&Edit", "Copy Note Path", "", "", &MainFrame::CopyPathCommand},
      {"F&ormat", "Text", "", "",
       &MainFrame::FormatCommand<markdown::Format::kText>},
      {"F&ormat", "Title", "", "",
       &MainFrame::FormatCommand<markdown::Format::kTitle>},
      {"F&ormat", "Subtitle", "", "",
       &MainFrame::FormatCommand<markdown::Format::kSubtitle>},
      {"F&ormat", "Section", "", "",
       &MainFrame::FormatCommand<markdown::Format::kSection>},
      {"F&ormat", nullptr, "", "", nullptr},
      {"F&ormat", "Bold", "", "",
       &MainFrame::FormatCommand<markdown::Format::kBold>},
      {"F&ormat", "Italic", "", "",
       &MainFrame::FormatCommand<markdown::Format::kItalic>},
      {"F&ormat", "Code", "", "",
       &MainFrame::FormatCommand<markdown::Format::kCode>},
      {"F&ormat", "Link", "", "",
       &MainFrame::FormatCommand<markdown::Format::kLink>},
      {"F&ormat", nullptr, "", "", nullptr},
      {"F&ormat", "Bulleted List", "", "",
       &MainFrame::FormatCommand<markdown::Format::kBullets>},
      {"F&ormat", "Numbered List", "", "",
       &MainFrame::FormatCommand<markdown::Format::kNumbers>},
      {"F&ormat", "Checklist", "", "",
       &MainFrame::FormatCommand<markdown::Format::kTasks>},
      {"F&ormat", "Quote", "", "",
       &MainFrame::FormatCommand<markdown::Format::kQuote>},
      {"&View", "Command Palette", "Ctrl+Shift+P", "",
       &MainFrame::PaletteCommand},
      {"&View", nullptr, "", "", nullptr},
      {"&View", "Toggle Preview", "Ctrl+Shift+V", "",
       &MainFrame::PreviewCommand},
      {"&View", "Preview to the Side", "", "Ctrl+K V",
       &MainFrame::SidePreviewCommand},
      {"&View", nullptr, "", "", nullptr},
      {"&View", "Toggle Sidebar", "Ctrl+B", "",
       &MainFrame::ToggleSidebarCommand},
      {"&View", "Focus Sidebar", "Ctrl+Shift+E", "",
       &MainFrame::FocusSidebarCommand},
      {"&View", "Toggle Backlinks", "Ctrl+Shift+B", "",
       &MainFrame::ToggleBacklinksCommand},
      {"&View", "Split Right", "Ctrl+\\", "", &MainFrame::SplitRightCommand},
      {"&View", "Split Down", "", "", &MainFrame::SplitDownCommand},
      {"&View", nullptr, "", "", nullptr},
      {"&View", "Zoom In", "Ctrl+=", "", &MainFrame::ZoomInCommand},
      {"&View", "Zoom Out", "Ctrl+-", "", &MainFrame::ZoomOutCommand},
      {"&View", "Reset Zoom", "Ctrl+0", "", &MainFrame::ZoomResetCommand},
      {"&View", nullptr, "", "", nullptr},
      {"&View", "Toggle Live Preview", "", "", &MainFrame::LivePreviewCommand},
      {"&View", "Toggle Formatting Bar", "", "", &MainFrame::FormatBarCommand},
      {"&View", "Toggle Vim Mode", "", "", &MainFrame::VimCommand},
      {"&View", "Toggle Light Theme", "", "", &MainFrame::ThemeCommand},
      {"&View", "Settings", "Ctrl+,", "", &MainFrame::SettingsCommand},
      {"&Go", "Quick Open", "Ctrl+P", "", &MainFrame::QuickOpenCommand},
      {"&Go", "Follow Link", "F12", "", &MainFrame::FollowLinkCommand},
      {"&Go", "Next Tab", "", "Ctrl+Tab", &MainFrame::NextTabCommand},
      {"&Go", "Previous Tab", "", "Ctrl+Shift+Tab",
       &MainFrame::PreviousTabCommand},
      {"&Go", "Reveal Note in Sidebar", "", "", &MainFrame::RevealCommand},
      {"&Help", "About Mandu'a", "", "", &MainFrame::AboutCommand},
  };
  return commands;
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
    if (command.title == nullptr) {
      menu->AppendSeparator();
      continue;
    }
    wxString label = command.title;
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

void MainFrame::PaletteCommand() {
  std::vector<std::string> titles;
  for (const Command& command : Commands()) {
    if (command.title != nullptr && command.run != &MainFrame::PaletteCommand) {
      titles.emplace_back(command.title);
    }
  }
  const auto find = [](const wxString& title) -> const Command* {
    for (const Command& command : Commands()) {
      if (command.title != nullptr && title == command.title) return &command;
    }
    return nullptr;
  };
  Palette palette(this, "Run a command", [&](const wxString& query) {
    std::vector<ListItem> items;
    for (const auto& title : FuzzyFilter(titles, query.utf8_string())) {
      const Command* command = find(Utf(title));
      const char* keys =
          command->shortcut[0] != '\0' ? command->shortcut : command->keys;
      items.push_back(
          {ListItem::Kind::kNote, Utf(title), Utf(title), keys, 0, true});
    }
    return items;
  });
  if (const auto choice = palette.Choose()) {
    if (const Command* command = find(choice->key)) Run(*command);
  }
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
  documents_->SaveAll();
  workspace_.InvalidateIndex();
  const auto ids = workspace_.Notes();
  Palette palette(this, "Open or create a note", [&](const wxString& query) {
    std::vector<ListItem> items;
    bool exact = false;
    for (const auto& id : FuzzyFilter(ids, query.utf8_string())) {
      const auto slash = id.find_last_of('/');
      ListItem item;
      item.key = Utf(id);
      item.label = Utf(id.substr(slash + 1));
      if (slash != std::string::npos) item.detail = Utf(id.substr(0, slash));
      exact = exact || item.key == query;
      items.push_back(std::move(item));
    }
    if (!exact && !query.Strip(wxString::both).empty()) {
      items.push_back({ListItem::Kind::kCreate, query,
                       "Create \"" + query + "\"", "", 0, true});
    }
    return items;
  });
  const auto choice = palette.Choose();
  if (!choice) return;
  if (choice->kind == ListItem::Kind::kCreate) {
    CreateNote(choice->key.utf8_string());
  } else {
    OpenNote(choice->key.utf8_string());
  }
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
