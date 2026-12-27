#include "desktop/tab_pane.h"

#include <wx/aui/dockart.h>
#include <wx/dcclient.h>

#include <utility>

#include "desktop/documents.h"
#include "desktop/tab_art.h"
#include "desktop/theme.h"

namespace mandua::gui {

TabPane::TabPane(wxWindow* parent, Handlers handlers)
    : wxAuiNotebook(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                    wxAUI_NB_TAB_MOVE | wxAUI_NB_CLOSE_ON_ALL_TABS |
                        wxAUI_NB_MIDDLE_CLICK_CLOSE | wxAUI_NB_SCROLL_BUTTONS |
                        wxBORDER_NONE),
      handlers_(std::move(handlers)) {
  SetArtProvider(new TabArt([this](const wxWindow* page) {
    auto* document = static_cast<Document*>(const_cast<wxWindow*>(page));
    return TabState{document->Preview(), document->Text().GetModify(),
                    handlers_.focused(*this)};
  }));
  Restyle();

  Bind(wxEVT_CHILD_FOCUS, [this](wxChildFocusEvent& event) {
    event.Skip();
    handlers_.activated(*this);
  });
  Bind(wxEVT_AUINOTEBOOK_PAGE_CHANGING, [this](wxAuiNotebookEvent& event) {
    event.Skip();
    // The tab strip reports clicks this way, also on the visible tab.
    if (event.GetEventObject() == this) return;
    if (auto* document = At(event.GetSelection())) {
      handlers_.clicked(*document);
    }
  });
  Bind(wxEVT_AUINOTEBOOK_PAGE_CHANGED, [this](wxAuiNotebookEvent& event) {
    event.Skip();
    ShowActive();
    handlers_.switched();
  });
  Bind(wxEVT_SIZE, [this](wxSizeEvent& event) {
    event.Skip();
    CallAfter([this] {
      ShowActive();
    });
  });
  Bind(wxEVT_AUINOTEBOOK_PAGE_CLOSE, [this](wxAuiNotebookEvent& event) {
    event.Veto();
    if (auto* document = At(event.GetSelection())) handlers_.close(*document);
  });
  Bind(wxEVT_AUINOTEBOOK_TAB_RIGHT_DOWN, [this](wxAuiNotebookEvent& event) {
    if (auto* document = At(event.GetSelection())) handlers_.menu(*document);
  });
  // The notebook itself reorders the tabs while they stay in the strip.
  Bind(wxEVT_AUINOTEBOOK_BEGIN_DRAG, [this](wxAuiNotebookEvent& event) {
    event.Skip();
    if (auto* tabs = Tabs()) {
      tabs->Unbind(wxEVT_MOUSE_CAPTURE_LOST, &TabPane::HandleCaptureLost, this);
      tabs->Bind(wxEVT_MOUSE_CAPTURE_LOST, &TabPane::HandleCaptureLost, this);
    }
  });
  Bind(wxEVT_AUINOTEBOOK_DRAG_MOTION, [this](wxAuiNotebookEvent& event) {
    event.Skip();
    if (auto* document = At(event.GetSelection())) {
      handlers_.drag(*document, wxGetMousePosition());
    }
  });
  Bind(wxEVT_AUINOTEBOOK_END_DRAG, [this](wxAuiNotebookEvent& event) {
    event.Skip();
    if (auto* document = At(event.GetSelection())) {
      handlers_.drop(*document, wxGetMousePosition());
    }
  });
}

void TabPane::HandleCaptureLost(wxMouseCaptureLostEvent& event) {
  event.Skip();
  handlers_.cancel();
}

Document* TabPane::At(int page) const {
  if (page < 0 || page >= static_cast<int>(GetPageCount())) return nullptr;
  return static_cast<Document*>(GetPage(static_cast<std::size_t>(page)));
}

std::vector<Document*> TabPane::All() const {
  std::vector<Document*> documents;
  auto* tabs = Tabs();
  if (tabs == nullptr) return documents;
  // The notebook keeps its own order when tabs move along the strip.
  for (std::size_t i = 0; i < tabs->GetPageCount(); ++i) {
    documents.push_back(static_cast<Document*>(tabs->GetWindowFromIdx(i)));
  }
  return documents;
}

Document* TabPane::Shown() const {
  return At(GetSelection());
}

wxAuiTabCtrl* TabPane::Tabs() const {
  wxAuiTabCtrl* tabs = nullptr;
  int index = 0;
  // A lookup that wxWidgets does not declare as const.
  if (GetPageCount() > 0) {
    const_cast<TabPane*>(this)->FindTab(GetPage(0), &tabs, &index);
  }
  return tabs;
}

void TabPane::Move(Document& document, int delta) {
  auto* tabs = Tabs();
  if (tabs == nullptr) return;
  const int to = tabs->GetIdxFromWindow(&document) + delta;
  if (to < 0 || to >= static_cast<int>(tabs->GetPageCount())) return;
  tabs->MovePage(&document, static_cast<std::size_t>(to));
  tabs->SetActivePage(&document);
  ShowActive();
}

void TabPane::ShowActive() {
  auto* tabs = Tabs();
  if (tabs == nullptr || Shown() == nullptr) return;
  tabs->Unbind(wxEVT_MOUSEWHEEL, &TabPane::HandleWheel, this);
  tabs->Bind(wxEVT_MOUSEWHEEL, &TabPane::HandleWheel, this);
  const int index = tabs->GetIdxFromWindow(Shown());
  if (index < 0) return;
  wxClientDC dc(tabs);
  const auto shows = [&](std::size_t first) {
    return tabs->IsTabVisible(index, static_cast<int>(first), &dc, tabs);
  };
  std::size_t first = tabs->GetTabOffset();
  if (static_cast<std::size_t>(index) < first) first = index;
  while (first < static_cast<std::size_t>(index) && !shows(first)) ++first;
  // Room left by tabs that were closed is for those hidden on the left.
  const int last = static_cast<int>(tabs->GetPageCount()) - 1;
  while (first > 0 && shows(first - 1) &&
         tabs->IsTabVisible(last, static_cast<int>(first) - 1, &dc, tabs)) {
    --first;
  }
  tabs->SetTabOffset(first);
  tabs->Refresh();
}

void TabPane::HandleWheel(wxMouseEvent& event) {
  auto* tabs = Tabs();
  if (tabs == nullptr || event.GetWheelRotation() == 0) return;
  // With Ctrl it zooms.
  if (event.ControlDown()) return event.Skip();
  const bool back = event.GetWheelRotation() > 0;
  const std::size_t first = tabs->GetTabOffset();
  wxClientDC dc(tabs);
  const int last = static_cast<int>(tabs->GetPageCount()) - 1;
  const bool more =
      !tabs->IsTabVisible(last, static_cast<int>(first), &dc, tabs);
  if (back ? first == 0 : !more) return;
  tabs->SetTabOffset(back ? first - 1 : first + 1);
  tabs->Refresh();
}

wxRect TabPane::Strip() const {
  const auto* tabs = Tabs();
  return tabs != nullptr ? tabs->GetScreenRect() : wxRect();
}

int TabPane::TabAt(const wxPoint& point) const {
  const auto* tabs = Tabs();
  if (tabs == nullptr) return -1;
  const wxPoint inside = tabs->ScreenToClient(point);
  wxWindow* page = nullptr;
  if (!tabs->TabHitTest(inside.x, inside.y, &page)) return -1;
  return tabs->GetIdxFromWindow(page);
}

wxRect TabPane::TabArea(int index) const {
  const auto* tabs = Tabs();
  if (tabs == nullptr) return {};
  wxRect area = tabs->GetPage(static_cast<std::size_t>(index)).rect;
  area.SetPosition(tabs->ClientToScreen(area.GetPosition()));
  return area;
}

void TabPane::Restyle() {
  const Theme& colours = Colours();
  SetTabCtrlHeight(Px(this, 36));
  wxAuiDockArt* art = m_mgr.GetArtProvider();
  art->SetColour(wxAUI_DOCKART_BACKGROUND_COLOUR, colours.border);
  art->SetColour(wxAUI_DOCKART_SASH_COLOUR, colours.border);
  art->SetMetric(wxAUI_DOCKART_PANE_BORDER_SIZE, 0);
  SetBackgroundColour(colours.surface);
  m_mgr.Update();
  ShowActive();
}

}  // namespace mandua::gui
