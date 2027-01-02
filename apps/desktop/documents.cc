#include "desktop/documents.h"

#include <wx/dcbuffer.h>
#include <wx/dcgraph.h>
#include <wx/sizer.h>

#include <algorithm>
#include <cmath>
#include <exception>
#include <map>
#include <utility>

#include "mandua/files.h"
#include "mandua/note_names.h"

#include "desktop/language.h"
#include "desktop/names.h"
#include "desktop/tab_pane.h"
#include "desktop/theme.h"

namespace mandua::gui {
namespace {

// Translucent rectangle drawn over the panes during a drag.
class Highlight : public wxWindow {
 public:
  Highlight(wxWindow* parent, const wxRect& area) {
    // Not wxBG_STYLE_TRANSPARENT: under a compositor wxGTK paints such a window
    // as part of its parent, below the panes. GTK blends plain windows anyway,
    // as long as nothing erases them first.
    SetBackgroundStyle(wxBG_STYLE_ERASE);
    Create(parent, wxID_ANY, area.GetPosition(), area.GetSize(), wxBORDER_NONE);
    Bind(wxEVT_ERASE_BACKGROUND, [](wxEraseEvent&) {});
    Bind(wxEVT_PAINT, [this](wxPaintEvent&) {
      wxPaintDC paint(this);
      wxGCDC dc(paint);
      const wxColour accent = Colours().accent;
      dc.SetPen(
          wxPen(wxColour(accent.Red(), accent.Green(), accent.Blue(), 160),
                Px(this, 1)));
      dc.SetBrush(
          wxBrush(wxColour(accent.Red(), accent.Green(), accent.Blue(), 56)));
      dc.DrawRectangle(GetClientRect());
    });
  }
};

// The half of an area on one side, or all of it for the centre.
wxRect Side(wxRect area, DropZone zone) {
  const int across = area.width / 2;
  const int down = area.height / 2;
  if (zone == DropZone::kRight) area.x += area.width - across;
  if (zone == DropZone::kBottom) area.y += area.height - down;
  if (zone == DropZone::kLeft || zone == DropZone::kRight) area.width = across;
  if (zone == DropZone::kTop || zone == DropZone::kBottom) area.height = down;
  return area;
}

}  // namespace

Document::Document(wxWindow* parent, EditSession session,
                   const Settings& settings, std::filesystem::path root)
    : wxPanel(parent),
      session_(std::move(session)),
      settings_(settings),
      root_(std::move(root)),
      versions_(new VersionBar(
          this,
          [this] {
            if (choose_) choose_(false);
          },
          [this] {
            if (choose_) choose_(true);
          })),
      formats_(new FormatBar(
          this,
          [this](markdown::Format format) {
            editor_->ApplyFormat(format);
            editor_->SetFocus();
          },
          [this] {
            if (set_date_) set_date_();
          },
          [this] {
            if (edit_table_) {
              edit_table_(static_cast<std::size_t>(editor_->GetCurrentPos()));
            }
          },
          [this] {
            if (insert_) insert_();
          })),
      editor_view_(new SmoothView(this)),
      editor_(new Editor(editor_view_, settings)) {
  NameIt(editor_, Tr("Note"));
  views_ = new wxBoxSizer(wxHORIZONTAL);
  views_->Add(editor_view_, 1, wxEXPAND);
  auto* sizer = new wxBoxSizer(wxVERTICAL);
  sizer->Add(versions_, 0, wxEXPAND);
  sizer->Add(formats_, 0, wxEXPAND | wxTOP, Px(this, 4));
  gap_ = sizer->AddSpacer(Px(this, 18));
  sizer->Add(views_, 1, wxEXPAND);
  SetSizer(sizer);
  editor_->OnImage([this](const std::string& address) {
    return LinkedImage(root_, Id(), address);
  });
  editor_->OnDate([this] {
    if (set_date_) set_date_();
  });
  editor_->OnTable([this](std::size_t at) {
    if (edit_table_) edit_table_(at);
  });
  editor_->Bind(wxEVT_SIZE, [this](wxSizeEvent& event) {
    formats_->SetIndent(editor_->Indent());
    event.Skip();
  });
  Restyle();
}

void Document::Restyle() {
  SetBackgroundColour(Colours().surface);
  editor_view_->SetBackgroundColour(Colours().surface);
  if (reader_view_ != nullptr) {
    reader_view_->SetBackgroundColour(Colours().surface);
  }
  editor_->ApplyAppearance(settings_);
  editor_->SetVim(settings_.vim_mode);
  versions_->Restyle();
  formats_->Restyle();
  formats_->SetIndent(editor_->Indent());
  PlaceFormats();
  if (divider_ != nullptr) divider_->SetBackgroundColour(Colours().border);
  Render();
  Refresh();
}

void Document::SetVersions(std::size_t count) {
  if (versions_->SetCount(count)) Layout();
}

void Document::PlaceFormats() {
  const bool shown =
      settings_.format_bar && view_ != View::kReading && !session_.ReadOnly();
  formats_->Show(shown);
  // The formatted text brings its own margin.
  const int gap = shown ? 6 : view_ == View::kReading ? 0 : 18;
  gap_->AssignSpacer(0, Px(this, gap));
  Layout();
}

void Document::UpdateFormats(bool current) {
  formats_->SetActive(current);
  if (!current) return;
  formats_->SetTextStyle(editor_->TextStyle());
  formats_->SetFormats(editor_->Formats());
}

void Document::Load() {
  loading_ = true;
  editor_->Load(session_.Contents(), session_.ReadOnly());
  loading_ = false;
  PlaceFormats();
  Render();
}

void Document::SetView(View view) {
  const View before = std::exchange(view_, view);
  // Without having scrolled, the editor is still where it was.
  const bool scrolled =
      before == View::kReading && reader_view_->Position() != reader_start_;
  if (view != View::kSource && reader_ == nullptr) {
    divider_ = new wxWindow(this, wxID_ANY, wxDefaultPosition, wxSize(1, -1),
                            wxBORDER_NONE);
    divider_->SetBackgroundColour(Colours().border);
    reader_view_ = new SmoothView(this);
    reader_view_->SetBackgroundColour(Colours().surface);
    reader_ = new MarkdownView(reader_view_, root_, settings_);
    reader_->OnFollow(follow_);
    reader_->Bind(wxEVT_CONTEXT_MENU, [this](wxContextMenuEvent&) {
      if (menu_) menu_();
    });
    views_->Add(divider_, 0, wxEXPAND);
    views_->Add(reader_view_, 1, wxEXPAND);
  }
  views_->Show(editor_view_, view != View::kReading);
  if (reader_ != nullptr) {
    views_->Show(divider_, view == View::kSplit);
    views_->Show(reader_view_, view != View::kSource);
  }
  PlaceFormats();
  Render();
  if (before == view || (before != View::kReading && view == View::kSource)) {
    return;
  }
  std::vector<std::pair<int, int>> rows;
  for (const auto& [byte, pixel] : reader_->Places()) {
    rows.emplace_back(editor_->PixelOf(byte), pixel);
  }
  if (before != View::kReading) {
    // Wrapping at another width may have moved it.
    editor_view_->Follow();
    reader_view_->MoveTo(Translate(editor_view_->Position(), rows));
    reader_start_ = reader_view_->Position();
  } else if (scrolled) {
    for (auto& [from, to] : rows) std::swap(from, to);
    editor_view_->MoveTo(Translate(reader_view_->Position(), rows));
  }
}

void Document::GoTo(std::size_t position) {
  editor_->GoTo(position);
  if (view_ == View::kSource) return;
  // Once it has its size.
  CallAfter([this, position] {
    if (view_ == View::kSource) return;
    std::vector<std::pair<int, int>> places;
    for (const auto& [byte, pixel] : reader_->Places()) {
      places.emplace_back(static_cast<int>(byte), pixel);
    }
    reader_view_->Reveal(Translate(static_cast<int>(position), places),
                         Px(this, 28));
  });
}

std::size_t Document::InSight() {
  if (view_ != View::kReading) return editor_->InSight();
  const int top = reader_view_->Position();
  const int bottom = top + reader_view_->GetClientSize().GetHeight();
  std::vector<std::pair<int, int>> places;
  std::optional<std::size_t> first;
  for (const auto& [byte, pixel] : reader_->Places()) {
    places.emplace_back(static_cast<int>(byte), pixel);
    if (!first && pixel >= top) first = byte;
  }
  const int cursor = editor_->GetCurrentPos();
  const int its = Translate(cursor, places);
  if (!first || (its >= top && its < bottom)) {
    return static_cast<std::size_t>(cursor);
  }
  return *first;
}

int Document::Above() const {
  if (view_ != View::kReading) return 0;
  // As much as the editor has, so that nothing moves when switching.
  return settings_.format_bar && !session_.ReadOnly()
             ? formats_->GetBestSize().GetHeight() + Px(this, 10)
             : Px(this, 18);
}

void Document::SetMissing(const std::set<std::string>& targets) {
  if (missing_ == targets) return;
  missing_ = targets;
  editor_->SetMissing(missing_);
  Render();
}

void Document::Render() {
  if (view_ == View::kSource) return;
  // Only files that are not UTF-8 are opened read-only.
  reader_->SetMissing(missing_);
  reader_->Render(Id(),
                  session_.ReadOnly()
                      ? mandua::Tr("*This file is not UTF-8 text.*")
                      : editor_->Bytes(),
                  Above());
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

struct Documents::Node {
  // Set for panes only.
  TabPane* pane = nullptr;
  bool columns = true;
  int share = 500;
  std::unique_ptr<Node> first;
  std::unique_ptr<Node> second;
  Node* parent = nullptr;
  wxRect area;
  wxRect divider;
  // Where a pane glides from, and whether its end shows first.
  wxRect from;
  bool from_end = false;
};

Documents::Documents(wxWindow* parent, Workspace& workspace,
                     const Settings& settings)
    : wxPanel(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize,
              wxBORDER_NONE),
      workspace_(workspace),
      settings_(settings),
      root_(std::make_unique<Node>()) {
  SetBackgroundStyle(wxBG_STYLE_PAINT);
  active_ = root_->pane = NewPane();
  Restyle();

  Bind(wxEVT_SIZE, [this](wxSizeEvent& event) {
    event.Skip();
    // GTK also tells about sizes that are as before, also amid a glide.
    if (GetClientSize() != root_->area.GetSize()) Arrange();
  });
  Bind(wxEVT_PAINT, [this](wxPaintEvent&) {
    // Only the dividers are visible between the panes.
    wxAutoBufferedPaintDC dc(this);
    UseScaleOf(dc, this);
    dc.SetBackground(wxBrush(Colours().surface));
    dc.Clear();
    dc.SetPen(*wxTRANSPARENT_PEN);
    dc.SetBrush(wxBrush(Colours().border));
    if (!frames_.Running()) DrawDividers(dc, *root_);
    if (divider_ != nullptr) {
      dc.SetPen(*wxTRANSPARENT_PEN);
      dc.SetBrush(wxBrush(Colours().accent));
      dc.DrawRectangle(divider_->divider);
    }
  });
  for (const auto& type : {wxEVT_MOTION, wxEVT_LEFT_DOWN, wxEVT_LEFT_UP,
                           wxEVT_LEFT_DCLICK, wxEVT_LEAVE_WINDOW}) {
    Bind(type, &Documents::DragDivider, this);
  }
  // GTK reports no keys to a window that has captured the mouse.
  escape_.Bind(wxEVT_TIMER, [this](wxTimerEvent&) {
    if (wxGetKeyState(WXK_ESCAPE)) CancelDrag();
  });
  Bind(wxEVT_MOUSE_CAPTURE_LOST, [this](wxMouseCaptureLostEvent&) {
    divider_ = nullptr;
    Refresh();
  });
}

Documents::~Documents() {
  // The panes report changes while they close their tabs.
  handlers_ = {};
  moving_ = true;
  DestroyChildren();
}

TabPane* Documents::NewPane() {
  TabPane::Handlers handlers;
  handlers.activated = [this](TabPane& pane) {
    Activate(pane);
  };
  handlers.clicked = [this](Document& document) {
    // Clicking the visible tab would leave the keyboard in the strip.
    CallAfter([this, page = &document] {
      if (Contains(page) && drag_ == Drag::kNone) ShowTab(*page);
    });
  };
  handlers.switched = [this] {
    Switched();
  };
  handlers.close = [this](Document& document) {
    // The notebook is still using the page, so close it afterwards.
    CallAfter([this, page = &document] {
      if (Contains(page) && handlers_.close) handlers_.close(*page);
    });
  };
  handlers.menu = [this](Document& document) {
    ShowTab(document);
    if (handlers_.tab_menu) handlers_.tab_menu(document);
  };
  handlers.drag = [this](Document& document, const wxPoint& point) {
    Hover(point, &document);
  };
  handlers.drop = [this](Document& document, const wxPoint& point) {
    const auto target = Drop(point, &document);
    if (!target) return;
    // Moving the tab may close the pane that is still handling the event.
    CallAfter([this, page = &document, target = *target] {
      const auto panes = Panes();
      if (Contains(page) &&
          std::find(panes.begin(), panes.end(), target.pane) != panes.end()) {
        Place(*page, target);
      }
    });
  };
  handlers.cancel = [this] {
    EndDrag();
  };
  handlers.preview = [this](TabPane& pane, bool side) {
    if (pane.Shown() == nullptr) return;
    ShowTab(*pane.Shown());
    if (handlers_.preview) handlers_.preview(side);
  };
  handlers.focused = [this](const TabPane& pane) {
    return &pane == active_ && root_->pane == nullptr;
  };
  // It shows a part of the pane while that glides, which has its size already.
  auto* frame = new wxPanel(this, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                            wxBORDER_NONE);
  frame->SetBackgroundColour(Colours().surface);
  return new TabPane(frame, std::move(handlers));
}

void Documents::Activate(TabPane& pane) {
  if (moving_ || &pane == active_) return;
  active_ = &pane;
  RepaintTabs();
  Switched();
}

void Documents::Switched() {
  if (moving_) return;
  auto* current = Current();
  if (current == last_) return;
  if (last_ != nullptr && last_ != left_) history_.Leave(Here(*last_));
  if (current != nullptr && last_ != nullptr) {
    current->Text().InheritVim(last_->Text());
  }
  last_ = current;
  if (current != nullptr) current->UpdateFormats(true);
  if (handlers_.switched) handlers_.switched();
}

Document* Documents::Current() const {
  return active_->Shown();
}

bool Documents::Contains(const Document* document) const {
  const auto all = All();
  return std::find(all.begin(), all.end(), document) != all.end();
}

std::vector<Document*> Documents::All() const {
  std::vector<Document*> documents;
  for (const auto* pane : Panes()) {
    const auto tabs = pane->All();
    documents.insert(documents.end(), tabs.begin(), tabs.end());
  }
  return documents;
}

std::vector<Document*> Documents::Pane(Document& document) const {
  const auto* pane = PaneOf(document);
  return pane != nullptr ? pane->All() : std::vector<Document*>();
}

Document* Documents::FindNote(const std::string& id) const {
  for (auto* document : All()) {
    if (document->Id() == id) return document;
  }
  return nullptr;
}

Document* Documents::Open(const std::string& id, bool preview) {
  auto* current = Current();
  stayed_ = current != nullptr && current->Id() == id;
  glanced_ = preview;
  // Before its tab may be taken by the other note.
  if (current != nullptr && !stayed_) history_.Leave(Here(*current), preview);
  left_ = current;
  auto* opened = OpenTab(id, preview);
  left_ = nullptr;
  return opened;
}

NotePlace Documents::Here(Document& document) {
  return PlaceIn(document.Id(), document.Text().Bytes(), document.InSight());
}

void Documents::GoTo(Document& document, std::size_t position) {
  if (stayed_) {
    history_.LeaveFor(Here(document),
                      PlaceIn(document.Id(), document.Text().Bytes(), position),
                      glanced_);
  }
  document.GoTo(position);
}

Document* Documents::Return(bool forward) {
  auto* current = Current();
  std::optional<NotePlace> here;
  if (current != nullptr) here = Here(*current);
  const View view = current != nullptr ? current->Showing() : View::kSource;
  const auto& root = workspace_.Root();
  const auto to =
      forward ? history_.Forward(here, root) : history_.Back(here, root);
  if (!to) return nullptr;
  const bool was_open = FindNote(to->id) != nullptr;
  left_ = current;
  auto* document = OpenTab(to->id, /*preview=*/true);
  left_ = nullptr;
  if (document == nullptr) return nullptr;
  if (!was_open) {
    document->SetView(view);
    RepaintTabs();
  }
  // If it is as it was left, nothing moves.
  const std::string text = document->Text().Bytes();
  const std::size_t at = FindPlace(text, *to);
  if (!was_open || PlaceIn(to->id, text, at).line != Here(*document).line) {
    document->GoTo(at);
  }
  return document;
}

Document* Documents::OpenTab(const std::string& id, bool preview) {
  if (auto* found = FindNote(id)) {
    if (!preview) Pin(*found);
    ShowTab(*found);
    return found;
  }
  if (preview) {
    for (auto* document : active_->All()) {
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
      new Document(active_, std::move(session), settings_, workspace_.Root());
  document->SetPreview(preview);
  document->Load();
  Watch(*document);
  active_->AddPage(document, "", /*select=*/true);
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
          if (Contains(page) && handlers_.follow) {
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
  editor.Bind(wxEVT_STC_UPDATEUI, [this, page](wxStyledTextEvent& event) {
    event.Skip();
    page->UpdateFormats(page == Current());
    if (page == Current() && handlers_.changed) handlers_.changed();
  });
  for (const auto& type :
       {wxEVT_STC_SAVEPOINTLEFT, wxEVT_STC_SAVEPOINTREACHED}) {
    editor.Bind(type, [this](wxStyledTextEvent&) {
      // It comes in the middle of a change of the text, and naming a tab may
      // paint the window at once.
      CallAfter([this] {
        RepaintTabs();
      });
    });
  }
  editor.Bind(wxEVT_CONTEXT_MENU, [this, page](wxContextMenuEvent&) {
    if (handlers_.editor_menu) handlers_.editor_menu(*page);
  });
  editor.OnAgain([this](const Due& next) {
    if (handlers_.again) handlers_.again(next);
  });
  page->OnVersions([this, page](bool keep) {
    // It may close the page, which has to be out of its button by then.
    CallAfter([this, page, keep] {
      if (!Contains(page) || !handlers_.version) return;
      ShowTab(*page);
      handlers_.version(*page, keep);
    });
  });
  page->OnSetDate([this, page] {
    // Not while the click is being handled.
    CallAfter([this, page] {
      if (!Contains(page) || !handlers_.set_date) return;
      ShowTab(*page);
      handlers_.set_date();
    });
  });
  page->OnTable([this, page](std::size_t at) {
    CallAfter([this, page, at] {
      if (!Contains(page) || !handlers_.table) return;
      ShowTab(*page);
      handlers_.table(*page, at);
    });
  });
  page->OnInsertFile([this, page] {
    CallAfter([this, page] {
      if (!Contains(page) || !handlers_.insert) return;
      ShowTab(*page);
      handlers_.insert();
    });
  });
  editor.OnModeChange([this, page] {
    if (page == Current() && handlers_.changed) handlers_.changed();
  });
  editor.OnVimCommand([this, page](const TypedCommand& command) {
    CallAfter([this, page, command] {
      if (Contains(page) && handlers_.command) handlers_.command(command);
    });
  });
  editor.OnLinks(
      [this, page](const markdown::Link& link) {
        CallAfter([this, page, link] {
          if (Contains(page) && handlers_.follow) {
            handlers_.follow(*page, (link.wiki ? "wiki:" : "") + link.target);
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
  TabPane* pane = PaneOf(document);
  if (pane == nullptr) return;
  pane->SetSelection(static_cast<std::size_t>(pane->GetPageIndex(&document)));
  Activate(*pane);
  document.Focus();
}

bool Documents::Save(Document& document) {
  Editor& editor = document.Text();
  if (!editor.GetModify()) return true;
  try {
    // Saving goes on in the copy, if there is one.
    const std::string before = document.Id();
    const auto result = document.Session().Save(editor.Bytes());
    editor.SetSavePoint();
    if (result && result->conflict) {
      Retitle(document);
      if (handlers_.conflict) handlers_.conflict(before, result->id);
    }
    const bool mended = !std::exchange(document.trouble, {}).empty();
    if (handlers_.changed) handlers_.changed();
    if (mended && handlers_.trouble) handlers_.trouble();
    if (handlers_.saved) handlers_.saved(document.Id());
    return true;
  } catch (const std::exception& error) {
    document.trouble = NotSaved(document.Id(), error.what());
    if (handlers_.trouble) handlers_.trouble();
    return false;
  }
}

std::string Documents::Trouble() const {
  for (const auto* document : All()) {
    if (!document->trouble.empty()) return document->trouble;
  }
  return {};
}

bool Documents::SaveAll() {
  bool saved = true;
  for (auto* document : All()) saved = Save(*document) && saved;
  return saved;
}

void Documents::MarkMissing() {
  for (auto* document : All()) {
    if (!document->IsShown() || document->Session().ReadOnly()) continue;
    document->SetMissing(
        workspace_.MissingLinks(document->Id(), document->Text().Bytes()));
  }
}

bool Documents::Close(Document& document) {
  if (!Save(document)) return false;
  closed_.push_back(document.Id());
  Discard(document);
  return true;
}

void Documents::Discard(Document& document) {
  TabPane* pane = PaneOf(document);
  if (pane == nullptr) return;
  const bool focused = document.Focused();
  moving_ = true;
  last_ = nullptr;
  pane->GlideTabs();
  pane->DeletePage(static_cast<std::size_t>(pane->GetPageIndex(&document)));
  if (pane->GetPageCount() == 0) Collapse(*pane);
  moving_ = false;
  last_ = Current();
  if (focused && last_ != nullptr) last_->Focus();
  RepaintTabs();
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

void Documents::SplitCurrent(DropZone side) {
  auto* document = Current();
  if (document == nullptr || active_->GetPageCount() < 2) return;
  Place(*document, {active_, side, -1, {}});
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

void Documents::MoveTab(int delta) {
  auto* document = Current();
  if (document == nullptr) return;
  Pin(*document);
  PaneOf(*document)->Move(*document, delta);
}

void Documents::NextPane() {
  const auto panes = Panes();
  const auto here = std::find(panes.begin(), panes.end(), active_);
  if (here == panes.end()) return;
  auto* next = here + 1 == panes.end() ? panes.front() : *(here + 1);
  if (auto* document = next->Shown()) ShowTab(*document);
}

void Documents::Pin(Document& document) {
  if (!document.Preview()) return;
  document.SetPreview(false);
  RepaintTabs();
}

void Documents::Follow(const FolderMove& move) {
  const std::map<std::string, std::string> moved(move.notes.begin(),
                                                 move.notes.end());
  history_.Rename(move.notes);
  for (auto& id : closed_) {
    if (const auto now = moved.find(id); now != moved.end()) id = now->second;
  }
  for (auto* document : All()) {
    const auto now = moved.find(document->Id());
    if (now == moved.end()) continue;
    if (document->Session().Follow(now->second)) document->Load();
    Retitle(*document);
  }
}

void Documents::DiscardFolder(const std::string& folder) {
  for (auto* document : All()) {
    if (document->Id().starts_with(folder + "/")) Discard(*document);
  }
}

void Documents::Retitle(Document& document) {
  TabPane* pane = PaneOf(document);
  if (pane == nullptr) return;
  const auto page = static_cast<std::size_t>(pane->GetPageIndex(&document));
  pane->SetPageToolTip(page, Utf(document.Id()));
  RepaintTabs();
}

std::vector<std::string> Documents::Ids() const {
  std::vector<std::string> ids;
  for (const auto* document : All()) {
    if (!document->Id().empty()) ids.push_back(document->Id());
  }
  return ids;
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

void Documents::Adopt() {
  for (auto* document : All()) {
    Editor& editor = document->Text();
    if (editor.GetModify() || !document->Session().Refresh()) continue;
    if (document->Id().empty()) {
      Discard(*document);
    } else if (document->Session().ReadOnly() || editor.GetReadOnly()) {
      document->Load();
    } else {
      editor.Adopt(document->Session().Contents());
      document->Render();
    }
  }
}

void Documents::RefreshDates() {
  for (auto* document : All()) document->Text().RefreshDates();
}

void Documents::Restyle() {
  SetBackgroundColour(Colours().surface);
  for (auto* pane : Panes()) {
    pane->GetParent()->SetBackgroundColour(Colours().surface);
    pane->Restyle();
  }
  for (auto* document : All()) document->Restyle();
  // The dividers scale with the zoom.
  Arrange();
  RepaintTabs();
}

void Documents::NameTabs() {
  const auto names = NamesApart(Ids());
  auto name = names.begin();
  for (auto* document : All()) {
    TabPane* pane = PaneOf(*document);
    const auto page = static_cast<std::size_t>(pane->GetPageIndex(document));
    const wxString text = Utf(*name++);
    if (pane->GetPageText(page) != text) pane->SetPageText(page, text);
  }
}

void Documents::RepaintTabs() {
  NameTabs();
  for (auto* pane : Panes()) {
    for (auto* child : pane->GetChildren()) child->Refresh();
  }
  const auto* current = Current();
  for (auto* document : All()) document->UpdateFormats(document == current);
}

Documents::Node* Documents::Find(Node& node,
                                 const std::function<bool(Node&)>& test) const {
  if (test(node)) return &node;
  if (node.pane != nullptr) return nullptr;
  auto* found = Find(*node.first, test);
  return found != nullptr ? found : Find(*node.second, test);
}

std::vector<TabPane*> Documents::Panes() const {
  std::vector<TabPane*> panes;
  Find(*root_, [&](const Node& node) {
    if (node.pane != nullptr) panes.push_back(node.pane);
    return false;
  });
  return panes;
}

TabPane* Documents::PaneOf(const Document& document) const {
  for (auto* pane : Panes()) {
    if (pane->FindPage(&document) != wxNOT_FOUND) return pane;
  }
  return nullptr;
}

TabPane* Documents::Split(TabPane& pane, DropZone side) {
  Node* node = Find(*root_, [&](const Node& candidate) {
    return candidate.pane == &pane;
  });
  auto old = std::make_unique<Node>();
  auto added = std::make_unique<Node>();
  old->pane = &pane;
  added->pane = NewPane();
  old->parent = added->parent = node;
  TabPane* created = added->pane;
  const bool before = side == DropZone::kLeft || side == DropZone::kTop;
  node->pane = nullptr;
  node->columns = side == DropZone::kLeft || side == DropZone::kRight;
  node->share = 500;
  node->first = std::move(before ? added : old);
  node->second = std::move(before ? old : added);
  Glide(created, side);
  return created;
}

void Documents::Collapse(TabPane& pane) {
  Node* node = Find(*root_, [&](const Node& candidate) {
    return candidate.pane == &pane;
  });
  Node* parent = node->parent;
  if (parent == nullptr) return;
  // The other part takes the place of both.
  const auto kept =
      std::move(parent->first.get() == node ? parent->second : parent->first);
  Node* above = parent->parent;
  *parent = std::move(*kept);
  parent->parent = above;
  if (parent->first) parent->first->parent = parent;
  if (parent->second) parent->second->parent = parent;
  divider_ = nullptr;
  if (active_ == &pane) {
    active_ = Find(*parent, [](const Node& candidate) {
                return candidate.pane != nullptr;
              })->pane;
  }
  auto* frame = pane.GetParent();
  frame->Hide();
  CallAfter([frame] {
    frame->Destroy();
  });
  Glide();
}

// A line in the middle of the room that can be grabbed.
void Documents::DrawDividers(wxDC& dc, const Node& node) const {
  if (node.pane != nullptr) return;
  const wxRect& room = node.divider;
  if (node.columns) {
    dc.DrawRectangle(room.x + room.width / 2, room.y, 1, room.height);
  } else {
    dc.DrawRectangle(room.x, room.y + room.height / 2, room.width, 1);
  }
  DrawDividers(dc, *node.first);
  DrawDividers(dc, *node.second);
}

void Documents::Arrange() {
  frames_.Stop();
  Arrange(*root_, GetClientRect());
  PutPanes(1);
  Refresh();
}

void Documents::Glide(const TabPane* added, DropZone side) {
  if (!Frames::Wanted() || !IsShownOnScreen()) return Arrange();
  Arrange(*root_, GetClientRect());
  Find(*root_, [&](Node& node) {
    if (node.pane == nullptr) return false;
    // From where it is seen now, also on the way somewhere else.
    node.from = node.pane->GetParent()->GetRect();
    if (node.pane != added) return false;
    const GlideOrigin origin = NewPaneOrigin(
        node.area.x, node.area.y, node.area.width, node.area.height, side);
    node.from = wxRect(origin.x, origin.y, origin.width, origin.height);
    node.from_end = origin.from_end;
    return false;
  });
  PutPanes(0);
  Refresh();
  // From the first frame, as there may be more to do before that.
  begins_ = true;
  frames_.Start([this](double now) {
    if (std::exchange(begins_, false)) {
      motion_.Start(0, 1, now, ScrollMotion::kLonger);
    }
    PutPanes(motion_.At(now));
    const bool more = !motion_.Done(now);
    // The lines between them come last.
    if (!more) Refresh();
    return more;
  });
}

void Documents::PutPanes(double progress) {
  Find(*root_, [&](Node& node) {
    if (node.pane == nullptr) return false;
    const auto between = [&](int from, int to) {
      return from + static_cast<int>(std::lround((to - from) * progress));
    };
    const wxRect& to = node.area;
    const wxPoint start(between(node.from.x, to.x), between(node.from.y, to.y));
    const wxPoint end(
        between(node.from.x + node.from.width, to.x + to.width),
        between(node.from.y + node.from.height, to.y + to.height));
    const wxSize seen(end.x - start.x, end.y - start.y);
    node.pane->GetParent()->SetSize(wxRect(start, seen));
    const wxPoint hidden = node.from_end
                               ? wxPoint(seen.x - to.width, seen.y - to.height)
                               : wxPoint();
    node.pane->SetSize(wxRect(hidden, to.GetSize()));
    if (progress >= 1) node.from_end = false;
    return false;
  });
}

void Documents::Arrange(Node& node, const wxRect& area) {
  node.area = area;
  if (node.pane != nullptr) return;
  const int gap = Px(this, 4);
  const int space =
      std::max(0, (node.columns ? area.width : area.height) - gap);
  const int size = space * node.share / 1000;
  wxRect first = area;
  wxRect second = area;
  node.divider = area;
  if (node.columns) {
    first.width = size;
    node.divider.x += size;
    node.divider.width = gap;
    second.x += size + gap;
    second.width = space - size;
  } else {
    first.height = size;
    node.divider.y += size;
    node.divider.height = gap;
    second.y += size + gap;
    second.height = space - size;
  }
  Arrange(*node.first, first);
  Arrange(*node.second, second);
}

void Documents::DragDivider(wxMouseEvent& event) {
  const auto share = [&](int position) {
    const int space =
        divider_->columns ? divider_->area.width : divider_->area.height;
    const int least = std::min(500, Px(this, 120) * 1000 / std::max(1, space));
    divider_->share =
        std::clamp(position * 1000 / std::max(1, space), least, 1000 - least);
    Arrange();
  };
  if (HasCapture()) {
    if (event.Dragging()) resized_ = true;
    // The last movement may only be reported by the release.
    if (resized_ && divider_ != nullptr) {
      share(divider_->columns ? event.GetX() - divider_->area.x
                              : event.GetY() - divider_->area.y);
    }
    if (event.LeftUp()) ReleaseMouse();
    return;
  }
  Node* under = event.Leaving() ? nullptr : Find(*root_, [&](const Node& node) {
    return node.pane == nullptr && node.divider.Contains(event.GetPosition());
  });
  if (under != divider_) {
    divider_ = under;
    SetCursor(under == nullptr ? wxNullCursor
                               : wxCursor(under->columns ? wxCURSOR_SIZEWE
                                                         : wxCURSOR_SIZENS));
    Refresh();
  }
  if (divider_ == nullptr) return;
  if (event.LeftDClick()) {
    divider_->share = 500;
    Glide();
  } else if (event.LeftDown()) {
    resized_ = false;
    CaptureMouse();
  }
}

std::optional<Documents::Target> Documents::TargetAt(
    const wxPoint& point, const Document* dragged) const {
  for (auto* pane : Panes()) {
    wxRect body = pane->GetScreenRect();
    if (!IsShownOnScreen() || !body.Contains(point)) continue;
    const bool own = dragged != nullptr && PaneOf(*dragged) == pane;
    const wxRect strip = pane->Strip();
    if (strip.Contains(point)) {
      if (own) return std::nullopt;
      const int index = pane->TabAt(point);
      const wxRect area = index < 0 ? strip : pane->TabArea(index);
      return Target{pane, DropZone::kCenter, index, area};
    }
    body.y += strip.height;
    body.height -= strip.height;
    const DropZone zone =
        ZoneAt(point.x - body.x, point.y - body.y, body.width, body.height);
    const bool useless = zone == DropZone::kCenter ? pane->Shown() == dragged
                                                   : pane->GetPageCount() == 1;
    if (own && useless) return std::nullopt;
    return Target{pane, zone, -1, Side(body, zone)};
  }
  return std::nullopt;
}

void Documents::Hover(const wxPoint& point, const Document* dragged) {
  const auto target = TargetAt(point, dragged);
  if (!target) {
    DragElsewhere();
    return;
  }
  if (drag_ == Drag::kCancelled) return;
  drag_ = Drag::kActive;
  if (!escape_.IsRunning()) escape_.Start(15);
  wxRect area = target->highlight;
  area.SetPosition(ScreenToClient(area.GetPosition()));
  if (highlight_ != nullptr && highlight_->GetRect() == area) return;
  // GTK paints siblings in creation order, so only a new window is on top.
  ClearHighlight();
  highlight_ = new Highlight(this, area);
}

std::optional<Documents::Target> Documents::Drop(const wxPoint& point,
                                                 const Document* dragged) {
  const bool cancelled = drag_ == Drag::kCancelled;
  EndDrag();
  return cancelled ? std::nullopt : TargetAt(point, dragged);
}

void Documents::ClearHighlight() {
  if (highlight_ != nullptr) highlight_->Destroy();
  highlight_ = nullptr;
}

void Documents::EndDrag() {
  drag_ = Drag::kNone;
  escape_.Stop();
  ClearHighlight();
}

bool Documents::CancelDrag() {
  if (drag_ == Drag::kNone) return false;
  if (drag_ == Drag::kCancelled) return true;
  drag_ = Drag::kCancelled;
  ClearHighlight();
  if (handlers_.drag_cancelled) handlers_.drag_cancelled();
  return true;
}

bool Documents::DragElsewhere() {
  if (drag_ == Drag::kCancelled) return false;
  drag_ = Drag::kActive;
  if (!escape_.IsRunning()) escape_.Start(15);
  ClearHighlight();
  return true;
}

void Documents::DragNote(const std::string& id, const wxPoint& point) {
  Hover(point, FindNote(id));
}

void Documents::DropNote(const std::string& id, const wxPoint& point) {
  auto* document = FindNote(id);
  const auto target = Drop(point, document);
  if (!target) return;
  if (document == nullptr) {
    // Opened in the pane first, so an unreadable note splits nothing.
    active_ = target->pane;
    document = Open(id, /*preview=*/false);
    if (document == nullptr) return;
  }
  Place(*document, *target);
}

void Documents::Place(Document& document, const Target& target) {
  Pin(document);
  TabPane* from = PaneOf(document);
  TabPane* to = target.zone == DropZone::kCenter
                    ? target.pane
                    : Split(*target.pane, target.zone);
  if (to != from) {
    moving_ = true;
    from->RemovePage(static_cast<std::size_t>(from->GetPageIndex(&document)));
    document.Reparent(to);
    const auto index = target.index < 0
                           ? to->GetPageCount()
                           : static_cast<std::size_t>(target.index);
    to->InsertPage(index, &document, "", /*select=*/true);
    active_ = to;
    if (from->GetPageCount() == 0) Collapse(*from);
    moving_ = false;
    Retitle(document);
  }
  ShowTab(document);
  Switched();
}

PaneLayout Documents::Describe(const Node& node) const {
  PaneLayout layout;
  if (node.pane != nullptr) {
    for (const auto* document : node.pane->All()) {
      layout.notes.push_back(document->Id());
    }
    if (const auto* shown = node.pane->Shown()) layout.shown = shown->Id();
    return layout;
  }
  layout.kind =
      node.columns ? PaneLayout::Kind::kColumns : PaneLayout::Kind::kRows;
  layout.share = node.share;
  layout.parts = {Describe(*node.first), Describe(*node.second)};
  return layout;
}

Session Documents::State() const {
  return {Describe(*root_), Current() != nullptr ? Current()->Id() : ""};
}

void Documents::Build(
    Node& node, const PaneLayout& layout,
    std::vector<std::pair<TabPane*, const PaneLayout*>>& panes) {
  if (layout.kind == PaneLayout::Kind::kTabs) {
    if (node.pane == nullptr) node.pane = NewPane();
    panes.emplace_back(node.pane, &layout);
    return;
  }
  node.columns = layout.kind == PaneLayout::Kind::kColumns;
  node.share = layout.share;
  node.first = std::make_unique<Node>();
  node.second = std::make_unique<Node>();
  node.first->parent = node.second->parent = &node;
  // The pane that already exists becomes the first one.
  node.first->pane = std::exchange(node.pane, nullptr);
  Build(*node.first, layout.parts.at(0), panes);
  Build(*node.second, layout.parts.at(1), panes);
}

void Documents::Restore(const Session& session) {
  std::vector<std::pair<TabPane*, const PaneLayout*>> panes;
  Build(*root_, session.layout, panes);
  Arrange();
  std::exception_ptr failure;
  for (const auto& [pane, layout] : panes) {
    for (const auto& id : layout->notes) {
      if (FindNote(id) != nullptr) continue;
      active_ = pane;
      try {
        Open(id, /*preview=*/false);
      } catch (const std::exception&) {
        failure = std::current_exception();
      }
    }
    if (auto* shown = FindNote(layout->shown)) ShowTab(*shown);
  }
  moving_ = true;
  for (const auto& [pane, layout] : panes) {
    if (pane->GetPageCount() == 0) Collapse(*pane);
  }
  moving_ = false;
  auto* focused = FindNote(session.focused);
  if (focused == nullptr) focused = Current();
  if (focused != nullptr) ShowTab(*focused);
  RepaintTabs();
  Switched();
  // Opening them was no jump.
  history_ = {};
  if (failure) std::rethrow_exception(failure);
}

}  // namespace mandua::gui
