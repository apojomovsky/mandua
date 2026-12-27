#include "desktop/date_dialog.h"

#include <wx/dcbuffer.h>
#include <wx/dcgraph.h>
#include <wx/sizer.h>

#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "desktop/language.h"
#include "desktop/theme.h"

namespace mandua::gui {
namespace {

using Part = DatePicker::Part;

constexpr int kWidth = 580;
constexpr int kDays = 7;
constexpr int kRowHeight = 27;

}  // namespace

// A page of the calendar, which takes the keyboard.
class DateDialog::Calendar : public wxWindow {
 public:
  Calendar(wxWindow* parent, DatePicker& picker, std::function<void()> changed,
           std::function<void()> accept)
      : wxWindow(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                 wxBORDER_NONE | wxWANTS_CHARS),
        picker_(picker) {
    SetBackgroundStyle(wxBG_STYLE_PAINT);
    SetFont(UiFont(9.5));
    SetMinSize(wxSize(Px(this, 262), (kDays + 1) * Px(this, kRowHeight)));
    Bind(wxEVT_PAINT, [this](wxPaintEvent&) {
      Paint();
    });
    for (const auto& type : {wxEVT_SET_FOCUS, wxEVT_KILL_FOCUS}) {
      Bind(type, [this](wxFocusEvent& event) {
        event.Skip();
        Refresh();
      });
    }
    Bind(wxEVT_MOTION, [this](wxMouseEvent& event) {
      const int cell = At(event.GetPosition());
      if (cell == hover_) return;
      hover_ = cell;
      SetCursor(cell >= 0 || cell <= kPrevious ? wxCursor(wxCURSOR_HAND)
                                               : wxNullCursor);
      Refresh();
    });
    Bind(wxEVT_LEAVE_WINDOW, [this](wxMouseEvent&) {
      hover_ = kNowhere;
      Refresh();
    });
    Bind(wxEVT_MOUSEWHEEL, [this, changed](wxMouseEvent& event) {
      picker_.MoveMonth(event.GetWheelRotation() > 0 ? -1 : 1);
      changed();
    });
    Bind(wxEVT_LEFT_DOWN, [this, changed, accept](wxMouseEvent& event) {
      const int cell = At(event.GetPosition());
      if (cell == kPrevious || cell == kNext) {
        picker_.MoveMonth(cell == kNext ? 1 : -1);
        return changed();
      }
      if (cell < 0) return;
      picker_.Pick(
          CalendarPage(picker_.Month())[static_cast<std::size_t>(cell)]);
      accept();
    });
  }

 private:
  static constexpr int kNowhere = -1;
  static constexpr int kPrevious = -2;
  static constexpr int kNext = -3;

  [[nodiscard]] wxRect Cell(int column, int row) const {
    const wxSize size = GetClientSize();
    const int left = size.x * column / kDays;
    const int height = size.y / (kDays + 1);
    return {left, row * height, size.x * (column + 1) / kDays - left, height};
  }

  [[nodiscard]] int At(const wxPoint& point) const {
    if (Cell(0, 0).Contains(point)) return kPrevious;
    if (Cell(kDays - 1, 0).Contains(point)) return kNext;
    for (int i = 0; i < static_cast<int>(kCalendarDays); ++i) {
      if (Cell(i % kDays, 2 + i / kDays).Contains(point)) return i;
    }
    return kNowhere;
  }

  void Paint() {
    wxAutoBufferedPaintDC buffer(this);
    const Theme& colours = Colours();
    buffer.SetBackground(wxBrush(colours.sidebar));
    buffer.Clear();
    wxGCDC dc(buffer);
    dc.SetFont(GetFont());
    const auto write = [&](const wxString& text, const wxRect& area,
                           const wxColour& colour) {
      dc.SetTextForeground(colour);
      dc.DrawLabel(text, area, wxALIGN_CENTER);
    };
    const auto arrow = [&](int column, bool right, bool hovered) {
      const wxRect area = Cell(column, 0);
      const int x = area.x + area.width / 2;
      const int y = area.y + area.height / 2;
      const int size = Px(this, 4);
      const int side = right ? -size / 2 : size / 2;
      dc.SetPen(wxPen(hovered ? colours.bright : colours.muted, Px(this, 2)));
      dc.DrawLine(x + side, y - size, x - side, y);
      dc.DrawLine(x - side, y, x + side, y + size);
    };
    arrow(0, false, hover_ == kPrevious);
    arrow(kDays - 1, true, hover_ == kNext);
    const Day month = picker_.Month();
    write(Utf(MonthName(month)), Cell(1, 0).Union(Cell(kDays - 2, 0)),
          colours.bright);
    for (int i = 0; i < kDays; ++i) {
      write(Utf(WeekdayLetters(i)), Cell(i, 1), colours.muted);
    }
    const auto page = CalendarPage(month);
    const auto chosen = picker_.Chosen();
    for (int i = 0; i < static_cast<int>(page.size()); ++i) {
      const Day day = page[static_cast<std::size_t>(i)];
      wxRect area = Cell(i % kDays, 2 + i / kDays);
      const bool on = chosen == day;
      area.Deflate(Px(this, 3), Px(this, 1));
      dc.SetPen(day == picker_.Today() ? wxPen(colours.accent)
                                       : *wxTRANSPARENT_PEN);
      dc.SetBrush(on            ? wxBrush(colours.accent)
                  : i == hover_ ? wxBrush(colours.raised)
                                : *wxTRANSPARENT_BRUSH);
      dc.DrawRoundedRectangle(area, Px(this, 5));
      if (on && HasFocus()) {
        // Which part has the keyboard is told by a line around it.
        wxRect ring = area;
        ring.Inflate(Px(this, 2));
        dc.SetPen(wxPen(colours.bright));
        dc.SetBrush(*wxTRANSPARENT_BRUSH);
        dc.DrawRoundedRectangle(ring, Px(this, 6));
      }
      write(wxString::Format("%u", static_cast<unsigned>(day.day())), area,
            on                             ? colours.surface
            : day.month() == month.month() ? colours.text
                                           : colours.muted);
    }
  }

  DatePicker& picker_;
  int hover_ = kNowhere;
};

DateDialog::DateDialog(wxWindow* parent, const Moment& now,
                       const std::optional<Due>& before)
    : wxDialog(parent, wxID_ANY, Tr("Set date"), wxDefaultPosition,
               wxDefaultSize, wxBORDER_NONE),
      picker_(now, before) {
  SetBackgroundColour(Colours().border);
  auto* panel = new wxPanel(this);
  panel->SetBackgroundColour(Colours().sidebar);
  query_ = new wxTextCtrl(panel, wxID_ANY, "");
  query_->SetFont(UiFont(12));
  auto* hint = new wxStaticText(
      panel, wxID_ANY, Tr("Type a date, such as fri 9pm, in 3 days or 14 jan"));
  hint->SetFont(UiFont(9.5));
  hint->SetForegroundColour(Colours().muted);
  list_ = new NoteList(panel, &Theme::sidebar);
  list_->SetHandlers({nullptr,
                      [this](const ListItem& item) {
                        picker_.Select(
                            static_cast<std::size_t>(wxAtoi(item.key)));
                        Accept();
                      },
                      nullptr, nullptr});
  calendar_ = new Calendar(
      panel, picker_,
      [this] {
        ShowPicked();
      },
      [this] {
        Accept();
      });
  auto* label = new wxStaticText(panel, wxID_ANY, Tr("Time"));
  label->SetFont(UiFont(10.5));
  time_ = new wxTextCtrl(panel, wxID_ANY, Utf(picker_.Time()));
  time_->SetFont(UiFont(10.5));
  time_->SetHint(Tr("none"));

  auto* middle = new wxBoxSizer(wxHORIZONTAL);
  middle->Add(list_, 1, wxEXPAND);
  middle->Add(calendar_, 0, wxEXPAND | wxLEFT | wxRIGHT, Px(this, 12));
  auto* bottom = new wxBoxSizer(wxHORIZONTAL);
  bottom->Add(label, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, Px(this, 12));
  bottom->Add(time_, 0, wxALIGN_CENTER_VERTICAL);
  auto* inner = new wxBoxSizer(wxVERTICAL);
  inner->Add(query_, 0, wxEXPAND | wxALL, Px(this, 10));
  inner->Add(hint, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, Px(this, 12));
  inner->Add(middle, 1, wxEXPAND);
  inner->Add(bottom, 0, wxEXPAND | wxALL, Px(this, 12));
  panel->SetSizer(inner);
  auto* outer = new wxBoxSizer(wxVERTICAL);
  outer->Add(panel, 1, wxEXPAND | wxALL, 1);
  SetSizer(outer);
  const wxRect frame = parent->GetScreenRect();
  const wxSize size(Px(this, kWidth), GetBestSize().y);
  SetSize(wxRect(
      wxPoint(frame.x + (frame.width - size.x) / 2, frame.y + Px(this, 90)),
      size));
  Layout();

  query_->Bind(wxEVT_TEXT, [this](wxCommandEvent&) {
    picker_.SetQuery(query_->GetValue().utf8_string());
    ShowRows();
  });
  time_->Bind(wxEVT_TEXT, [this](wxCommandEvent&) {
    picker_.SetTime(time_->GetValue().utf8_string());
    time_->SetForegroundColour(picker_.TimeIsValid() ? Colours().text
                                                     : Colours().warning);
  });
  // A click brings the keyboard along.
  const auto follow = [this](wxWindow* window, Part part) {
    window->Bind(wxEVT_SET_FOCUS, [this, part](wxFocusEvent& event) {
      event.Skip();
      picker_.GoTo(part);
      ShowPicked();
    });
  };
  follow(query_, Part::kList);
  follow(calendar_, Part::kCalendar);
  follow(time_, Part::kTime);
  Bind(wxEVT_CHAR_HOOK, &DateDialog::HandleKey, this);
  // GTK gives a form the clicks that go to the window below.
  Bind(wxEVT_LEFT_DOWN, [this](wxMouseEvent& event) {
    if (!GetClientRect().Contains(event.GetPosition())) EndModal(wxID_CANCEL);
    event.Skip();
  });
  ShowRows();
  query_->SetFocus();
}

std::optional<DateAnswer> DateDialog::Ask() {
  answer_.reset();
  ShowModal();
  return answer_;
}

void DateDialog::ShowRows() {
  std::vector<ListItem> items;
  for (const auto& choice : picker_.Choices()) {
    ListItem item;
    item.key = wxString::Format("%zu", items.size());
    item.label = Utf(choice.label);
    item.detail = Utf(choice.detail);
    items.push_back(std::move(item));
  }
  if (items.empty()) {
    ListItem none;
    none.label = Tr("No such date");
    items.push_back(std::move(none));
  }
  list_->SetItems(std::move(items), "");
  ShowPicked();
}

void DateDialog::ShowPicked() {
  // The list says nothing about a day of the calendar.
  if (!picker_.Listed()) {
    list_->Deselect();
  } else {
    list_->Select(wxString::Format("%zu", picker_.Selected()));
  }
  calendar_->Refresh();
}

void DateDialog::Go(Part part) {
  if (part == Part::kList) {
    query_->SetFocus();
  } else if (part == Part::kCalendar) {
    calendar_->SetFocus();
  } else {
    time_->SetFocus();
    time_->SelectAll();
  }
}

void DateDialog::Accept() {
  answer_ = picker_.Answer();
  if (answer_) {
    EndModal(wxID_OK);
  } else if (!picker_.TimeIsValid()) {
    Go(Part::kTime);
  }
}

void DateDialog::HandleKey(wxKeyEvent& event) {
  const Part part = picker_.Where();
  const bool calendar = part == Part::kCalendar;
  const auto move = [&](int days) {
    picker_.MoveDay(days);
    ShowPicked();
  };
  switch (event.GetKeyCode()) {
    case WXK_ESCAPE:
      return EndModal(wxID_CANCEL);
    case WXK_RETURN:
    case WXK_NUMPAD_ENTER:
      return Accept();
    case WXK_TAB: {
      const int step = event.ShiftDown() ? 2 : 1;
      return Go(static_cast<Part>((static_cast<int>(part) + step) % 3));
    }
    case WXK_PAGEUP:
    case WXK_PAGEDOWN:
      picker_.MoveMonth(event.GetKeyCode() == WXK_PAGEUP ? -1 : 1);
      return ShowPicked();
    case WXK_UP:
    case WXK_DOWN: {
      const int step = event.GetKeyCode() == WXK_UP ? -1 : 1;
      if (calendar) return move(step * kDays);
      if (part == Part::kTime) return event.Skip();
      picker_.Step(step);
      return ShowPicked();
    }
    case WXK_LEFT:
    case WXK_RIGHT:
      if (!calendar) return event.Skip();
      return move(event.GetKeyCode() == WXK_LEFT ? -1 : 1);
    case WXK_DELETE:
      if (part != Part::kList || !query_->IsEmpty()) return event.Skip();
      answer_ = DateAnswer{};
      return EndModal(wxID_OK);
    default:
      event.Skip();
  }
}

}  // namespace mandua::gui
