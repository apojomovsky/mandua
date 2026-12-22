#include "gui/main_frame.h"

#include <wx/menu.h>
#include <wx/msgdlg.h>
#include <wx/sizer.h>
#include <wx/stattext.h>

#include <cctype>
#include <exception>
#include <utility>
#include <vector>

#include "gui/palette.h"
#include "gui/theme.h"
#include "mandua/note_tree.h"

namespace mandua::gui {
namespace {

wxString Text(const std::string& utf8) {
  return wxString::FromUTF8(utf8.data(), utf8.size());
}

std::string Utf8(const wxString& text) {
  const auto buffer = text.utf8_str();
  return std::string(buffer.data(), buffer.length());
}

// Markdown punctuation such as `#` or `-` on its own is not a word.
std::size_t CountWords(const std::string& text) {
  std::size_t words = 0;
  bool counted = false;
  for (const char c : text) {
    const auto byte = static_cast<unsigned char>(c);
    if (std::isspace(byte)) {
      counted = false;
    } else if (!counted && (byte >= 0x80 || std::isalnum(byte))) {
      counted = true;
      ++words;
    }
  }
  return words;
}

wxString Breadcrumb(const std::string& id) {
  wxString text = Text(id);
  text.Replace("/", "  /  ");
  return text;
}

wxWindow* Divider(wxWindow* parent) {
  auto* line = new wxPanel(parent, wxID_ANY, wxDefaultPosition, wxSize(1, 1));
  line->SetBackgroundColour(kBorder);
  return line;
}

wxWindow* EmptyState(wxWindow* parent) {
  auto* panel = new wxPanel(parent);
  panel->SetBackgroundColour(kSurface);
  auto* sizer = new wxBoxSizer(wxVERTICAL);
  sizer->AddStretchSpacer();
  const auto add = [&](const wxString& text, const wxFont& font,
                       const wxColour& colour) {
    auto* label = new wxStaticText(panel, wxID_ANY, text);
    label->SetFont(font);
    label->SetForegroundColour(colour);
    sizer->Add(label, 0, wxALIGN_CENTER | wxBOTTOM, panel->FromDIP(10));
  };
  add("Mandu'a", UiFont(24, wxFONTWEIGHT_BOLD), kBright);
  add("your second brain", UiFont(12), kMuted);
  add(" ", UiFont(12), kMuted);
  add("Ctrl+N   new note", UiFont(11), kMuted);
  add("Ctrl+P   quick open", UiFont(11), kMuted);
  add("Ctrl+Shift+F   search", UiFont(11), kMuted);
  add("Ctrl+,   settings", UiFont(11), kMuted);
  sizer->AddStretchSpacer();
  panel->SetSizer(sizer);
  return panel;
}

}  // namespace

template <typename Action>
void MainFrame::Guard(Action action) {
  try {
    action();
  } catch (const std::exception& error) {
    Report(wxString::FromUTF8(error.what()), /*warning=*/true);
  }
}

MainFrame::MainFrame(const std::filesystem::path& root)
    : wxFrame(nullptr, wxID_ANY, "Mandu'a"),
      root_(root),
      workspace_(root),
      session_(workspace_),
      settings_(LoadSettings(root)),
      autosave_(this),
      recount_(this) {
  SetBackgroundColour(kSidebar);
  SetMinSize(FromDIP(wxSize(640, 400)));
  SetSize(FromDIP(wxSize(1200, 780)));

  auto* sizer = new wxBoxSizer(wxHORIZONTAL);
  sidebar_ = BuildSidebar();
  sizer->Add(sidebar_, 0, wxEXPAND);
  sizer->Add(BuildContent(), 1, wxEXPAND);
  SetSizer(sizer);

  Bind(wxEVT_CHAR_HOOK, &MainFrame::HandleShortcut, this);
  Bind(wxEVT_CLOSE_WINDOW, &MainFrame::HandleClose, this);
  Bind(
      wxEVT_TIMER,
      [this](wxTimerEvent&) {
        Save();
      },
      autosave_.GetId());
  Bind(
      wxEVT_TIMER,
      [this](wxTimerEvent&) {
        Recount();
      },
      recount_.GetId());
  Bind(wxEVT_ACTIVATE, [this](wxActivateEvent& event) {
    if (!IsBeingDeleted()) {
      if (event.GetActive()) {
        ReloadExternalChanges();
      } else {
        Save();
      }
    }
    event.Skip();
  });

  editor_->OnModeChange([this] {
    UpdateState();
  });
  editor_->SetVim(settings_.vim_mode);

  Guard([this] {
    const auto ids = workspace_.Notes();
    if (!ids.empty()) session_.Open(ids.front());
    RefreshSidebar();
  });
  ShowNote();
  if (!session_.Id().empty()) editor_->SetFocus();
  Centre();
}

wxWindow* MainFrame::BuildSidebar() {
  auto* panel = new wxPanel(this);
  panel->SetBackgroundColour(kSidebar);
  panel->SetMinSize(FromDIP(wxSize(270, -1)));
  auto* title =
      new Bar(panel, {kSidebar, UiFont(12, wxFONTWEIGHT_BOLD), /*height=*/48});
  title->SetLeft("Mandu'a", kBright);
  title->SetRight("+", kAccent);
  title->OnRightClick([this] {
    NewNote();
  });

  search_ = new wxTextCtrl(panel, wxID_ANY, "", wxDefaultPosition,
                           wxDefaultSize, wxTE_PROCESS_ENTER);
  search_->SetFont(UiFont(10.5));
  search_->SetHint("Search notes");
  search_->Bind(wxEVT_TEXT_ENTER, [this](wxCommandEvent&) {
    Guard([this] {
      const auto ids = workspace_.Notes(Utf8(search_->GetValue()));
      if (!ids.empty() && OpenNote(ids.front())) editor_->SetFocus();
    });
  });
  search_->Bind(wxEVT_TEXT, [this](wxCommandEvent&) {
    Guard([this] {
      RefreshSidebar();
    });
  });
  search_->Bind(wxEVT_KEY_DOWN, [this](wxKeyEvent& event) {
    if (event.GetKeyCode() == WXK_DOWN) {
      tree_->SetFocus();
      tree_->Move(1);
    } else {
      event.Skip();
    }
  });

  tree_ = new NoteList(panel, kSidebar);
  tree_->SetHandlers({[this](const ListItem& item) {
                        if (item.kind == ListItem::Kind::kNote)
                          OpenNote(Utf8(item.key));
                      },
                      [this](const ListItem& item) {
                        Activate(item);
                      },
                      [this](const ListItem& item, bool menu) {
                        if (item.kind != ListItem::Kind::kNote) return;
                        const std::string id = Utf8(item.key);
                        if (!menu) return TrashNote(id);
                        wxMenu context;
                        context.Append(wxID_DELETE, "Move to trash");
                        if (tree_->GetPopupMenuSelectionFromUser(context) ==
                            wxID_DELETE) {
                          TrashNote(id);
                        }
                      }});

  auto* sizer = new wxBoxSizer(wxVERTICAL);
  sizer->Add(title, 0, wxEXPAND);
  sizer->Add(search_, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(10));
  sizer->Add(tree_, 1, wxEXPAND);
  panel->SetSizer(sizer);
  return panel;
}

wxWindow* MainFrame::BuildContent() {
  auto* panel = new wxPanel(this);
  panel->SetBackgroundColour(kSurface);
  header_ = new Bar(panel, {kSurface, UiFont(10.5), /*height=*/47});
  status_ = new Bar(panel, {kSidebar, UiFont(9.5), /*height=*/28});

  page_ = new wxPanel(panel);
  page_->SetBackgroundColour(kSurface);
  editor_ = new Editor(page_);
  auto* page_sizer = new wxBoxSizer(wxVERTICAL);
  page_sizer->Add(editor_, 1, wxEXPAND | wxTOP, FromDIP(20));
  page_->SetSizer(page_sizer);
  empty_ = EmptyState(panel);

  editor_->Bind(wxEVT_STC_CHANGE, [this](wxStyledTextEvent&) {
    if (loading_) return;
    autosave_.StartOnce(800);
    // Counting words reads the whole note, so it waits for a pause in typing.
    recount_.StartOnce(150);
    Report("");
  });
  // Also follows every change.
  editor_->Bind(wxEVT_STC_UPDATEUI, [this](wxStyledTextEvent&) {
    UpdateState();
  });

  auto* column = new wxBoxSizer(wxVERTICAL);
  column->Add(header_, 0, wxEXPAND);
  column->Add(Divider(panel), 0, wxEXPAND);
  column->Add(page_, 1, wxEXPAND);
  column->Add(empty_, 1, wxEXPAND);
  column->Add(Divider(panel), 0, wxEXPAND);
  column->Add(status_, 0, wxEXPAND);
  panel->SetSizer(column);

  auto* bordered = new wxPanel(this);
  auto* row = new wxBoxSizer(wxHORIZONTAL);
  bordered->SetBackgroundColour(kBorder);
  panel->Reparent(bordered);
  row->Add(panel, 1, wxEXPAND | wxLEFT, 1);
  bordered->SetSizer(row);
  return bordered;
}

void MainFrame::RefreshSidebar() {
  const auto query = Utf8(search_->GetValue());
  const auto ids = workspace_.Notes(query);
  // Search results are always shown, even inside collapsed folders.
  const auto rows =
      BuildTree(ids, query.empty() ? collapsed_ : std::set<std::string>{});
  std::vector<ListItem> items;
  for (const auto& row : rows) {
    ListItem item;
    item.kind = row.folder ? ListItem::Kind::kFolder : ListItem::Kind::kNote;
    item.key = Text(row.path);
    item.label = Text(row.name);
    item.depth = row.depth;
    item.expanded = !query.empty() || !collapsed_.count(row.path);
    items.push_back(std::move(item));
  }
  tree_->SetItems(std::move(items), Text(session_.Id()));
}

void MainFrame::ShowNote() {
  const bool open = !session_.Id().empty();
  loading_ = true;
  editor_->Load(session_.Contents(), session_.ReadOnly());
  loading_ = false;
  Recount();
  page_->Show(open);
  empty_->Show(!open);
  page_->GetParent()->Layout();
  if (!open) {
    // Shortcuts are only delivered while a visible control has the focus.
    sidebar_->Show();
    Layout();
    tree_->SetFocus();
  }
  if (session_.ReadOnly()) {
    Report("Read-only: this file is not UTF-8 text", /*warning=*/true);
  } else {
    Report("");
  }
  UpdateState();
}

void MainFrame::Recount() {
  recount_.Stop();
  words_ = CountWords(editor_->Bytes());
  UpdateState();
}

void MainFrame::UpdateState() {
  const auto& id = session_.Id();
  if (id.empty()) {
    header_->SetLeft("", kMuted);
    header_->SetRight("", kMuted);
    status_->SetRight("", kMuted);
    SetTitle("Mandu'a");
    return;
  }
  const bool dirty = !session_.ReadOnly() && editor_->GetModify();
  header_->SetLeft(Breadcrumb(id), kText);
  if (session_.ReadOnly()) {
    header_->SetRight("Read-only", kWarning);
  } else {
    header_->SetRight(dirty ? "Editing" : "Saved", dirty ? kAccent : kMuted);
  }
  const int position = editor_->GetCurrentPos();
  wxString mode = editor_->ModeName();
  if (!mode.empty()) mode += "    ";
  status_->SetRight(
      mode + wxString::Format("%zu %s    Ln %d, Col %d", words_,
                              words_ == 1 ? "word" : "words",
                              editor_->LineFromPosition(position) + 1,
                              editor_->GetColumn(position) + 1),
      kMuted);
  SetTitle(Text(id) + wxString::FromUTF8(" \xe2\x80\x94 Mandu'a"));
}

void MainFrame::Report(const wxString& message, bool warning) {
  // A conflict notice stays until dismissed, whatever else happens.
  if (!notice_.empty()) {
    status_->SetLeft(notice_, kWarning);
  } else {
    status_->SetLeft(message, warning ? kWarning : kMuted);
  }
}

bool MainFrame::Save() {
  autosave_.Stop();
  if (session_.Id().empty()) return true;
  try {
    const auto result = session_.Save(editor_->Bytes());
    if (result && result->conflict) {
      notice_ = "This note changed on disk. Your version is in \"" +
                Text(result->id) + "\" (Esc to dismiss)";
      Report("");
      RefreshSidebar();
    }
    editor_->SetSavePoint();
    UpdateState();
    return true;
  } catch (const std::exception& error) {
    Report("Save failed: " + wxString::FromUTF8(error.what()),
           /*warning=*/true);
    return false;
  }
}

bool MainFrame::OpenNote(const std::string& id) {
  if (id == session_.Id()) return true;
  if (!Save()) return false;
  bool opened = false;
  Guard([&] {
    opened = session_.Open(id);
    // Rescanning the notes here would make arrowing through them lag.
    if (!opened || !tree_->Select(Text(id))) RefreshSidebar();
    ShowNote();
  });
  return opened;
}

void MainFrame::CreateNote(const std::string& name) {
  if (!Save()) return;
  Guard([&] {
    const auto id = workspace_.Create(name);
    search_->ChangeValue("");
    collapsed_.clear();
    session_.Open(id);
    RefreshSidebar();
    ShowNote();
    editor_->SetFocus();
    editor_->DocumentEnd();
    Report("Created " + Text(id));
  });
}

void MainFrame::TrashNote(const std::string& id) {
  wxMessageDialog confirm(this, "Move \"" + Text(id) + "\" to the trash?",
                          "Mandu'a", wxYES_NO | wxNO_DEFAULT);
  confirm.SetExtendedMessage("The file is kept in the .trash folder.");
  if (confirm.ShowModal() != wxID_YES || !Save()) return;
  Guard([&] {
    const bool current = id == session_.Id();
    if (!workspace_.Trash(id)) return;
    if (current) session_.Close();
    RefreshSidebar();
    if (current) ShowNote();
    Report("Moved to .trash: " + Text(id));
  });
}

void MainFrame::Activate(const ListItem& item) {
  const std::string key = Utf8(item.key);
  if (item.kind == ListItem::Kind::kFolder) {
    if (!collapsed_.erase(key)) collapsed_.insert(key);
    Guard([this] {
      RefreshSidebar();
    });
  } else if (OpenNote(key)) {
    editor_->SetFocus();
  }
}

void MainFrame::QuickOpen() {
  if (!Save()) return;
  Guard([this] {
    workspace_.InvalidateIndex();
    const auto ids = workspace_.Notes();
    Palette palette(this, "Open or create a note", [&](const wxString& query) {
      std::vector<ListItem> items;
      bool exact = false;
      for (const auto& id : FuzzyFilter(ids, Utf8(query))) {
        const auto slash = id.find_last_of('/');
        ListItem item;
        item.key = Text(id);
        item.label = Text(id.substr(slash + 1));
        if (slash != std::string::npos) item.detail = Text(id.substr(0, slash));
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
      CreateNote(Utf8(choice->key));
    } else if (OpenNote(Utf8(choice->key))) {
      editor_->SetFocus();
    }
  });
}

void MainFrame::NewNote() {
  Palette palette(
      this, "Name the new note, e.g. projects/Roadmap",
      [](const wxString& query) {
        std::vector<ListItem> items;
        if (!query.Strip(wxString::both).empty()) {
          items.push_back({ListItem::Kind::kCreate, query,
                           "Create \"" + query + "\"", "", 0, true});
        }
        return items;
      });
  if (const auto choice = palette.Choose()) CreateNote(Utf8(choice->key));
}

void MainFrame::ShowSettings() {
  Palette palette(this, "Settings", [this](const wxString&) {
    const wxString state = settings_.vim_mode ? "on" : "off";
    return std::vector<ListItem>{
        {ListItem::Kind::kNote, "vim", "Vim mode", state, 0, true}};
  });
  if (palette.Choose()) {
    settings_.vim_mode = !settings_.vim_mode;
    editor_->SetVim(settings_.vim_mode);
    Guard([this] {
      SaveSettings(root_, settings_);
      Report(settings_.vim_mode ? "Vim mode on" : "Vim mode off");
    });
  }
  if (!session_.Id().empty()) editor_->SetFocus();
}

void MainFrame::ReloadExternalChanges() {
  Guard([this] {
    workspace_.InvalidateIndex();
    const bool dirty = !session_.Id().empty() && !session_.ReadOnly() &&
                       editor_->Bytes() != session_.Contents();
    // Unsaved edits stay; saving them creates a conflict copy if needed.
    if (!dirty && session_.Refresh()) ShowNote();
    RefreshSidebar();
  });
}

void MainFrame::HandleShortcut(wxKeyEvent& event) {
  const int key = event.GetKeyCode();
  if (key == WXK_ESCAPE && editor_->HasFocus() && editor_->Modal()) {
    return event.Skip();
  }
  if (key == WXK_ESCAPE && search_->HasFocus()) {
    search_->Clear();
    editor_->SetFocus();
    return;
  }
  if (key == WXK_ESCAPE && !notice_.empty()) {
    notice_.clear();
    Report("");
    return;
  }
  if (!event.ControlDown() || event.AltDown()) return event.Skip();
  if (key == 'N') {
    NewNote();
  } else if (key == 'P') {
    QuickOpen();
  } else if (key == 'F') {
    sidebar_->Show();
    Layout();
    workspace_.InvalidateIndex();
    search_->SetFocus();
    search_->SelectAll();
  } else if (key == 'B' && !session_.Id().empty()) {
    sidebar_->Show(!sidebar_->IsShown());
    Layout();
    if (!sidebar_->IsShown()) editor_->SetFocus();
  } else if (key == ',') {
    ShowSettings();
  } else if (key == 'S') {
    Save();
  } else if (key == 'Q') {
    Close();
  } else if (key == 'D' && event.ShiftDown() && !session_.Id().empty()) {
    TrashNote(session_.Id());
  } else {
    event.Skip();
  }
}

void MainFrame::HandleClose(wxCloseEvent& event) {
  if (!Save() && event.CanVeto() &&
      wxMessageBox("Your last edits could not be saved. Discard them?",
                   "Mandu'a", wxYES_NO | wxNO_DEFAULT, this) != wxYES) {
    event.Veto();
    return;
  }
  Destroy();
}

}  // namespace mandua::gui
