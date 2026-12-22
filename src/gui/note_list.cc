#include "gui/note_list.h"

#include <wx/control.h>
#include <wx/dcbuffer.h>
#include <wx/dcgraph.h>

#include <algorithm>
#include <utility>

#include "gui/theme.h"

namespace mandua::gui {

NoteList::NoteList(wxWindow* parent, wxColour Theme::* background)
    : wxVScrolledWindow(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                        wxBORDER_NONE | wxWANTS_CHARS),
      background_(background) {
  SetBackgroundStyle(wxBG_STYLE_PAINT);
  Restyle();
  Bind(wxEVT_PAINT, [this](wxPaintEvent&) {
    Paint();
  });
  Bind(wxEVT_SIZE, [this](wxSizeEvent& event) {
    Refresh();
    event.Skip();
  });
  Bind(wxEVT_KEY_DOWN, &NoteList::HandleKey, this);
  Bind(wxEVT_MOTION, [this](wxMouseEvent& event) {
    const int row = RowAt(event);
    if (row != hover_) {
      hover_ = row;
      Refresh();
    }
  });
  Bind(wxEVT_LEAVE_WINDOW, [this](wxMouseEvent&) {
    hover_ = -1;
    Refresh();
  });
  Bind(wxEVT_LEFT_DOWN, [this](wxMouseEvent& event) {
    SetFocus();
    const int row = RowAt(event);
    if (row < 0) return;
    selected_ = row;
    Refresh();
    // The handlers may replace the rows.
    const ListItem item = items_[static_cast<std::size_t>(row)];
    if (handlers_.select && item.kind == ListItem::Kind::kNote) {
      handlers_.select(item);
    } else {
      Activate();
    }
  });
  Bind(wxEVT_LEFT_DCLICK, [this](wxMouseEvent& event) {
    const int row = RowAt(event);
    if (row < 0) return;
    selected_ = row;
    Refresh();
    Activate();
  });
  Bind(wxEVT_RIGHT_DOWN, [this](wxMouseEvent& event) {
    if (!handlers_.menu) return;
    SetFocus();
    const int row = RowAt(event);
    if (row < 0) return handlers_.menu(nullptr);
    selected_ = row;
    Refresh();
    const ListItem item = items_[static_cast<std::size_t>(row)];
    handlers_.menu(&item);
  });
}

void NoteList::Restyle() {
  SetFont(UiFont(10.5));
  // Row heights depend on the zoom.
  SetRowCount(items_.size());
  Refresh();
}

const ListItem* NoteList::Current() const {
  return Selected() ? &items_[static_cast<std::size_t>(selected_)] : nullptr;
}

void NoteList::SetHandlers(Handlers handlers) {
  handlers_ = std::move(handlers);
}

void NoteList::SetItems(std::vector<ListItem> items, const wxString& selected) {
  items_ = std::move(items);
  selected_ = -1;
  hover_ = -1;
  SetRowCount(items_.size());
  if (!Select(selected)) Refresh();
}

bool NoteList::Select(const wxString& key) {
  for (std::size_t i = 0; i < items_.size(); ++i) {
    if (items_[i].kind == ListItem::Kind::kFolder || items_[i].key != key) {
      continue;
    }
    selected_ = static_cast<int>(i);
    if (!IsVisible(i)) ScrollToRow(i);
    Refresh();
    return true;
  }
  return false;
}

void NoteList::Move(int delta) {
  if (items_.empty()) return;
  const int last = static_cast<int>(items_.size()) - 1;
  selected_ = std::clamp(selected_ + delta, 0, last);
  const auto row = static_cast<std::size_t>(selected_);
  if (row < GetVisibleRowsBegin()) {
    ScrollToRow(row);
  } else if (row + 1 >= GetVisibleRowsEnd()) {
    ScrollRows(delta);
  }
  Refresh();
  if (handlers_.select) handlers_.select(items_[row]);
}

void NoteList::Activate() {
  if (!Selected() || !handlers_.activate) return;
  // The handler may replace the rows.
  const ListItem item = items_[static_cast<std::size_t>(selected_)];
  handlers_.activate(item);
}

wxCoord NoteList::OnGetRowHeight(std::size_t) const {
  return Px(this, 30);
}

bool NoteList::Selected() const {
  return selected_ >= 0 && selected_ < static_cast<int>(items_.size());
}

int NoteList::RowAt(const wxMouseEvent& event) const {
  const int row = VirtualHitTest(event.GetY());
  return row >= 0 && row < static_cast<int>(items_.size()) ? row : -1;
}

void NoteList::HandleKey(wxKeyEvent& event) {
  switch (event.GetKeyCode()) {
    case WXK_UP:
      Move(-1);
      break;
    case WXK_DOWN:
      Move(1);
      break;
    case WXK_RETURN:
      Activate();
      break;
    case WXK_DELETE:
      if (Selected() && handlers_.remove) {
        handlers_.remove(items_[static_cast<std::size_t>(selected_)]);
      }
      break;
    default:
      event.Skip();
  }
}

void NoteList::Paint() {
  wxAutoBufferedPaintDC buffer(this);
  buffer.SetBackground(wxBrush(Colours().*background_));
  buffer.Clear();
  wxGCDC dc(buffer);
  dc.SetFont(GetFont());
  int top = 0;
  for (auto row = GetVisibleRowsBegin(); row < GetVisibleRowsEnd(); ++row) {
    const int height = OnGetRowHeight(row);
    DrawRow(dc, row, wxRect(0, top, GetClientSize().GetWidth(), height));
    top += height;
  }
}

void NoteList::DrawRow(wxDC& dc, std::size_t row, const wxRect& area) const {
  const ListItem& item = items_[row];
  const bool selected = static_cast<int>(row) == selected_;
  wxRect pill = area;
  pill.Deflate(Px(this, 8), Px(this, 1));
  if (selected || static_cast<int>(row) == hover_) {
    dc.SetPen(*wxTRANSPARENT_PEN);
    dc.SetBrush(wxBrush(selected ? Colours().selection : Colours().raised));
    dc.DrawRoundedRectangle(pill, Px(this, 6));
  }
  const int text_top = area.y + (area.height - dc.GetCharHeight()) / 2;
  int left = pill.x + Px(this, 10) + item.depth * Px(this, 14);
  if (item.kind == ListItem::Kind::kFolder) {
    // A chevron drawn with lines renders identically with any font.
    const int middle = area.y + area.height / 2;
    const int size = Px(this, 3);
    dc.SetPen(wxPen(Colours().muted, Px(this, 2)));
    if (item.expanded) {
      dc.DrawLine(left, middle - size / 2, left + size, middle + size / 2);
      dc.DrawLine(left + size, middle + size / 2, left + 2 * size,
                  middle - size / 2);
    } else {
      dc.DrawLine(left + size / 2, middle - size, left + 3 * size / 2, middle);
      dc.DrawLine(left + 3 * size / 2, middle, left + size / 2, middle + size);
    }
  }
  left += Px(this, 14);

  const int right = pill.GetRight() - Px(this, 10);
  int detail_width = 0;
  if (!item.detail.empty()) {
    const wxString detail = wxControl::Ellipsize(
        item.detail, dc, wxELLIPSIZE_START, pill.width / 2);
    detail_width = dc.GetTextExtent(detail).GetWidth() + Px(this, 8);
    dc.SetTextForeground(Colours().muted);
    dc.DrawText(detail, right - detail_width + Px(this, 8), text_top);
  }
  wxColour colour = selected ? Colours().bright : Colours().text;
  if (item.kind == ListItem::Kind::kFolder) colour = Colours().muted;
  if (item.kind == ListItem::Kind::kCreate) colour = Colours().accent;
  dc.SetTextForeground(colour);
  dc.DrawText(wxControl::Ellipsize(item.label, dc, wxELLIPSIZE_END,
                                   right - left - detail_width),
              left, text_top);
}

}  // namespace mandua::gui
