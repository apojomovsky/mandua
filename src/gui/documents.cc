#include "gui/documents.h"

#include <wx/aui/dockart.h>
#include <wx/sizer.h>

#include <exception>

#include "gui/tab_art.h"
#include "gui/theme.h"

namespace mandua::gui {
namespace {

wxString Utf(const std::string& text) {
  return wxString::FromUTF8(text.data(), text.size());
}

}  // namespace

Document::Document(wxWindow* parent, EditSession session,
                   const Settings& settings, std::filesystem::path root)
    : wxPanel(parent),
      session_(std::move(session)),
      settings_(settings),
      root_(std::move(root)),
      editor_(new Editor(this, settings)) {
  auto* sizer = new wxBoxSizer(wxHORIZONTAL);
  sizer->Add(editor_, 1, wxEXPAND | wxTOP, Px(this, 18));
  SetSizer(sizer);
  Restyle();
}

void Document::Restyle() {
  SetBackgroundColour(Colours().surface);
  editor_->ApplyAppearance(settings_);
  editor_->SetVim(settings_.vim_mode);
  if (divider_ != nullptr) divider_->SetBackgroundColour(Colours().border);
  Render();
  Refresh();
}

void Document::Load() {
  loading_ = true;
  editor_->Load(session_.Contents(), session_.ReadOnly());
  loading_ = false;
  Render();
}

void Document::SetView(View view) {
  view_ = view;
  if (view != View::kSource && reader_ == nullptr) {
    divider_ = new wxWindow(this, wxID_ANY, wxDefaultPosition, wxSize(1, -1),
                            wxBORDER_NONE);
    divider_->SetBackgroundColour(Colours().border);
    reader_ = new MarkdownView(this, root_, settings_);
    reader_->OnFollow(follow_);
    reader_->Bind(wxEVT_CONTEXT_MENU, [this](wxContextMenuEvent&) {
      if (menu_) menu_();
    });
    GetSizer()->Add(divider_, 0, wxEXPAND);
    GetSizer()->Add(reader_, 1, wxEXPAND);
  }
  GetSizer()->Show(editor_, view != View::kReading);
  if (reader_ != nullptr) {
    GetSizer()->Show(divider_, view == View::kSplit);
    GetSizer()->Show(reader_, view != View::kSource);
  }
  Layout();
  Render();
}

void Document::Render() {
  if (view_ == View::kSource) return;
  // Only files that are not UTF-8 are opened read-only.
  reader_->Render(Id(), session_.ReadOnly() ? "*This file is not UTF-8 text.*"
                                            : editor_->Bytes());
}

void Document::Focus() {
  if (view_ == View::kReading) {
    reader_->SetFocus();
  } else {
    editor_->SetFocus();
  }
}

bool Document::Focused() const {
  return editor_->HasFocus() || (reader_ != nullptr && reader_->HasFocus());
}

Documents::Documents(wxWindow* parent, Workspace& workspace,
                     const Settings& settings)
    : wxAuiNotebook(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                    wxAUI_NB_TAB_MOVE | wxAUI_NB_TAB_SPLIT |
                        wxAUI_NB_CLOSE_ON_ALL_TABS |
                        wxAUI_NB_MIDDLE_CLICK_CLOSE | wxBORDER_NONE),
      workspace_(workspace),
      settings_(settings) {
  SetArtProvider(new TabArt([](const wxWindow* page) {
    auto* document = static_cast<Document*>(const_cast<wxWindow*>(page));
    return TabState{document->Preview(), document->Text().GetModify()};
  }));
  Restyle();

  Bind(wxEVT_AUINOTEBOOK_PAGE_CLOSE, [this](wxAuiNotebookEvent& event) {
    // The notebook is still using the page, so close it afterwards.
    event.Veto();
    if (auto* document = At(event.GetSelection())) {
      CallAfter([this, document] {
        if (GetPageIndex(document) != wxNOT_FOUND && handlers_.close) {
          handlers_.close(*document);
        }
      });
    }
  });
  Bind(wxEVT_AUINOTEBOOK_TAB_RIGHT_DOWN, [this](wxAuiNotebookEvent& event) {
    if (auto* document = At(event.GetSelection())) {
      ShowTab(*document);
      if (handlers_.tab_menu) handlers_.tab_menu(*document);
    }
  });
  Bind(wxEVT_AUINOTEBOOK_PAGE_CHANGED, [this](wxAuiNotebookEvent& event) {
    event.Skip();
    auto* current = Current();
    if (current != nullptr && last_ != nullptr && current != last_) {
      current->Text().TakeRegister(last_->Text());
    }
    last_ = current;
    if (handlers_.switched) handlers_.switched();
  });
}

Document* Documents::At(int page) const {
  if (page < 0 || page >= static_cast<int>(GetPageCount())) return nullptr;
  return static_cast<Document*>(GetPage(static_cast<std::size_t>(page)));
}

Document* Documents::Current() const {
  return At(GetSelection());
}

Document* Documents::FindNote(const std::string& id) const {
  for (auto* document : All()) {
    if (document->Id() == id) return document;
  }
  return nullptr;
}

std::vector<Document*> Documents::All() const {
  std::vector<Document*> documents;
  for (std::size_t i = 0; i < GetPageCount(); ++i) {
    documents.push_back(static_cast<Document*>(GetPage(i)));
  }
  return documents;
}

std::vector<Document*> Documents::Pane(Document& document) {
  std::vector<Document*> documents;
  wxAuiTabCtrl* tabs = nullptr;
  int index = 0;
  if (FindTab(&document, &tabs, &index)) {
    for (std::size_t i = 0; i < tabs->GetPageCount(); ++i) {
      documents.push_back(static_cast<Document*>(tabs->GetPage(i).window));
    }
  }
  return documents;
}

Document* Documents::Open(const std::string& id, bool preview) {
  if (auto* found = FindNote(id)) {
    if (!preview) Pin(*found);
    ShowTab(*found);
    return found;
  }
  if (preview) {
    for (auto* document : All()) {
      if (!document->Preview() || document->Text().GetModify()) continue;
      // Look first: a failed open would empty the reused tab.
      if (!workspace_.Read(id)) return nullptr;
      if (!document->Session().Open(id)) return nullptr;
      document->Load();
      Retitle(*document);
      ShowTab(*document);
      // Reusing the current tab does not change the page.
      if (handlers_.switched) handlers_.switched();
      return document;
    }
  }
  EditSession session(workspace_);
  if (!session.Open(id)) return nullptr;
  auto* document =
      new Document(this, std::move(session), settings_, workspace_.Root());
  document->SetPreview(preview);
  document->Load();
  Watch(*document);
  AddPage(document, "", /*select=*/true);
  Retitle(*document);
  ShowTab(*document);
  return document;
}

void Documents::Watch(Document& document) {
  Document* page = &document;
  Editor& editor = document.Text();
  document.SetReaderHandlers(
      [this, page](const std::string& target) {
        // Following may replace the page that is still handling the click.
        CallAfter([this, page, target] {
          if (GetPageIndex(page) != wxNOT_FOUND && handlers_.follow) {
            handlers_.follow(*page, target);
          }
        });
      },
      [this, page] {
        if (handlers_.reader_menu) handlers_.reader_menu(*page);
      });
  editor.Bind(wxEVT_STC_CHANGE, [this, page](wxStyledTextEvent&) {
    if (page->Loading()) return;
    if (page->Preview()) Pin(*page);
    if (handlers_.edited) handlers_.edited();
  });
  // Also follows every change.
  editor.Bind(wxEVT_STC_UPDATEUI, [this, page](wxStyledTextEvent&) {
    if (page == Current() && handlers_.changed) handlers_.changed();
  });
  for (const auto& type :
       {wxEVT_STC_SAVEPOINTLEFT, wxEVT_STC_SAVEPOINTREACHED}) {
    editor.Bind(type, [this](wxStyledTextEvent&) {
      RepaintTabs();
    });
  }
  editor.Bind(wxEVT_CONTEXT_MENU, [this, page](wxContextMenuEvent&) {
    if (handlers_.editor_menu) handlers_.editor_menu(*page);
  });
  editor.OnModeChange([this, page] {
    if (page == Current() && handlers_.changed) handlers_.changed();
  });
  editor.OnLinks(
      [this, page](const std::string& target) {
        CallAfter([this, page, target] {
          if (GetPageIndex(page) != wxNOT_FOUND && handlers_.follow) {
            handlers_.follow(*page, "wiki:" + target);
          }
        });
      },
      [this, page] {
        std::vector<std::string> names;
        // A list that cannot be read is not worth interrupting typing.
        try {
          names = workspace_.LinkNames(page->Id());
        } catch (const std::exception&) {
        }
        return names;
      });
  editor.OnAttach(
      [this, page] {
        return handlers_.paste && handlers_.paste(*page);
      },
      [this, page](const wxArrayString& files) {
        if (handlers_.drop) handlers_.drop(*page, files);
      });
}

void Documents::ShowTab(Document& document) {
  const int page = GetPageIndex(&document);
  if (page == wxNOT_FOUND) return;
  SetSelection(static_cast<std::size_t>(page));
  document.Focus();
}

bool Documents::Save(Document& document) {
  Editor& editor = document.Text();
  if (!editor.GetModify()) return true;
  try {
    const auto result = document.Session().Save(editor.Bytes());
    editor.SetSavePoint();
    if (result && result->conflict) {
      Retitle(document);
      if (handlers_.conflict) handlers_.conflict(result->id);
    }
    if (handlers_.changed) handlers_.changed();
    return true;
  } catch (const std::exception& error) {
    if (handlers_.failed) handlers_.failed(error.what());
    return false;
  }
}

bool Documents::SaveAll() {
  bool saved = true;
  for (auto* document : All()) saved = Save(*document) && saved;
  return saved;
}

bool Documents::Close(Document& document) {
  if (!Save(document)) return false;
  closed_.push_back(document.Id());
  Discard(document);
  return true;
}

void Documents::Discard(Document& document) {
  const int page = GetPageIndex(&document);
  if (page == wxNOT_FOUND) return;
  const bool focused = document.Focused();
  last_ = nullptr;
  DeletePage(static_cast<std::size_t>(page));
  last_ = Current();
  if (focused && last_ != nullptr) last_->Focus();
  if (handlers_.switched) handlers_.switched();
}

void Documents::Reopen() {
  while (!closed_.empty()) {
    const std::string id = closed_.back();
    closed_.pop_back();
    if (FindNote(id) == nullptr && Open(id, /*preview=*/false) != nullptr) {
      return;
    }
  }
}

void Documents::SplitCurrent(int direction) {
  auto* document = Current();
  if (document == nullptr || Pane(*document).size() < 2) return;
  Pin(*document);
  Split(static_cast<std::size_t>(GetSelection()), direction);
  document->Focus();
}

void Documents::Step(int delta) {
  auto* document = Current();
  if (document == nullptr) return;
  const auto pane = Pane(*document);
  const int count = static_cast<int>(pane.size());
  for (int i = 0; i < count; ++i) {
    if (pane[static_cast<std::size_t>(i)] != document) continue;
    ShowTab(
        *pane[static_cast<std::size_t>(((i + delta) % count + count) % count)]);
    return;
  }
}

void Documents::Pin(Document& document) {
  if (!document.Preview()) return;
  document.SetPreview(false);
  RepaintTabs();
}

void Documents::Retitle(Document& document) {
  const int page = GetPageIndex(&document);
  if (page == wxNOT_FOUND) return;
  const std::string& id = document.Id();
  const auto slash = id.find_last_of('/');
  SetPageText(static_cast<std::size_t>(page), Utf(id.substr(slash + 1)));
  SetPageToolTip(static_cast<std::size_t>(page), Utf(id));
  RepaintTabs();
}

void Documents::Reload() {
  for (auto* document : All()) {
    Editor& editor = document->Text();
    // Unsaved edits stay; saving them creates a conflict copy if needed.
    if (editor.GetModify() || !document->Session().Refresh()) continue;
    if (document->Id().empty()) {
      Discard(*document);
      continue;
    }
    const int cursor = editor.GetCurrentPos();
    document->Load();
    editor.GotoPos(cursor);
  }
}

void Documents::Restyle() {
  const Theme& colours = Colours();
  SetTabCtrlHeight(Px(this, 36));
  wxAuiDockArt* art = m_mgr.GetArtProvider();
  art->SetColour(wxAUI_DOCKART_BACKGROUND_COLOUR, colours.border);
  art->SetColour(wxAUI_DOCKART_SASH_COLOUR, colours.border);
  art->SetMetric(wxAUI_DOCKART_SASH_SIZE, Px(this, 4));
  SetBackgroundColour(colours.surface);
  for (auto* document : All()) document->Restyle();
  m_mgr.Update();
  RepaintTabs();
}

void Documents::RepaintTabs() {
  for (auto* child : GetChildren()) child->Refresh();
}

}  // namespace mandua::gui
