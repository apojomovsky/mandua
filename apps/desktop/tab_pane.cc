#include "desktop/tab_pane.h"

#include <wx/aui/dockart.h>
#include <wx/dcclient.h>

#include <cmath>
#include <utility>

#include "desktop/documents.h"
#include "desktop/language.h"
#include "desktop/names.h"
#include "desktop/tab_art.h"
#include "desktop/theme.h"

namespace mandua::gui {

TabPane::TabPane(wxWindow* parent, Handlers handlers)
    : wxAuiNotebook(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                    wxAUI_NB_TAB_MOVE | wxAUI_NB_CLOSE_ON_ALL_TABS |
                        wxAUI_NB_MIDDLE_CLICK_CLOSE | wxAUI_NB_SCROLL_BUTTONS |
                        wxBORDER_NONE),
      handlers_(std::move(handlers)) {
  const auto state = [this](const wxWindow* page) {
    auto* document = static_cast<Document*>(const_cast<wxWindow*>(page));
    return TabState{document->Preview(), document->Text().GetModify(),
                    handlers_.focused(*this),
                    document->Showing() == View::kReading ? TabArt::kPreview
                    : document->Showing() == View::kSplit ? TabArt::kSidePreview
                                                          : 0};
  };
  SetArtProvider(new TabArt(state, [this](const wxWindow* page, int x) {
    return PlaceOf(page, x);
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
  Bind(wxEVT_AUINOTEBOOK_BUTTON, [this](wxAuiNotebookEvent& event) {
    const int button = event.GetInt();
    if (button != TabArt::kPreview && button != TabArt::kSidePreview) {
      return event.Skip();
    }
    handlers_.preview(*this, button == TabArt::kSidePreview);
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
    // The notebook changes their order after this.
    CallAfter([this, before = All()] {
      if (All() != before) GlideTabs();
    });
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
  GlideTabs();
  tabs->MovePage(&document, static_cast<std::size_t>(to));
  tabs->SetActivePage(&document);
  ShowActive();
}

void TabPane::GlideTabs() {
  if (!Frames::Wanted() || !IsShownOnScreen()) return;
  from_ = drawn_;
  drawn_.clear();
  motion_.Start(0, 1, Frames::Now(), ScrollMotion::kLonger);
  frames_.Start([this](double now) {
    const bool more = !motion_.Done(now);
    if (!more) from_.clear();
    if (auto* tabs = Tabs()) tabs->Refresh();
    return more;
  });
}

int TabPane::PlaceOf(const wxWindow* page, int x) {
  if (const auto from = from_.find(page); from != from_.end()) {
    x = from->second + static_cast<int>(std::lround((x - from->second) *
                                                    motion_.At(Frames::Now())));
  }
  return drawn_[page] = x;
}

void TabPane::ShowActive() {
  auto* tabs = Tabs();
  if (tabs == nullptr || Shown() == nullptr) return;
  tabs->Unbind(wxEVT_MOUSEWHEEL, &TabPane::HandleWheel, this);
  tabs->Bind(wxEVT_MOUSEWHEEL, &TabPane::HandleWheel, this);
  PlaceButtons(*tabs);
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

// Narrow panes have room for the tabs only.
void TabPane::PlaceButtons(wxAuiTabCtrl& tabs) {
  tabs.Unbind(wxEVT_MOTION, &TabPane::HandleMotion, this);
  tabs.Bind(wxEVT_MOTION, &TabPane::HandleMotion, this);
  tabs.Unbind(wxEVT_LEFT_DOWN, &TabPane::HandlePress, this);
  tabs.Bind(wxEVT_LEFT_DOWN, &TabPane::HandlePress, this);
  const bool room = GetClientSize().GetWidth() >= Px(this, 360);
  const wxString state = room ? "buttons" : "tabs";
  if (tabs.GetName() == state) return;
  tabs.SetName(state);
  NameIt(&tabs, Tr("Tabs"));
  for (const int button : {TabArt::kPreview, TabArt::kSidePreview}) {
    if (room) {
      tabs.AddButton(button, wxRIGHT);
    } else {
      tabs.RemoveButton(button);
    }
  }
}

void TabPane::HandleMotion(wxMouseEvent& event) {
  event.Skip();
  auto* tabs = Tabs();
  wxAuiTabContainerButton* button = nullptr;
  if (tabs == nullptr ||
      !tabs->ButtonHitTest(event.GetX(), event.GetY(), &button) ||
      (button->id != TabArt::kPreview && button->id != TabArt::kSidePreview)) {
    return;
  }
  const wxString hint =
      button->id == TabArt::kPreview
          ? Tr(CommandTitle(CommandId::kPreview)) + " (Alt+P)"
          : Tr(CommandTitle(CommandId::kSidePreview)) + " (Alt+V)";
  // After the notebook, which has none for its buttons.
  tabs->CallAfter([tabs, hint] {
    if (tabs->GetToolTipText() != hint) tabs->SetToolTip(hint);
  });
}

// The notebook ignores a press on a button that nothing moved over before,
// which is what a finger does, or a pointer that lands on it from another
// window.
void TabPane::HandlePress(wxMouseEvent& event) {
  event.Skip();
  auto* tabs = Tabs();
  if (tabs == nullptr) return;
  wxMouseEvent arrival(wxEVT_MOTION);
  arrival.SetPosition(event.GetPosition());
  arrival.SetEventObject(tabs);
  tabs->ProcessWindowEvent(arrival);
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
  art->SetColour(wxAUI_DOCKART_BACKGROUND_COLOUR, colours.surface);
  art->SetColour(wxAUI_DOCKART_SASH_COLOUR, colours.border);
  art->SetMetric(wxAUI_DOCKART_PANE_BORDER_SIZE, 0);
  SetBackgroundColour(colours.surface);
  m_mgr.Update();
  ShowActive();
}

}  // namespace mandua::gui
