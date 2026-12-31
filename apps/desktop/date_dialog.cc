#include "desktop/date_dialog.h"

#include <wx/dcbuffer.h>
#include <wx/dcgraph.h>
#include <wx/display.h>
#include <wx/settings.h>
#include <wx/sizer.h>
#ifdef __WXGTK__
#include <gtk/gtk.h>
#endif

#include <algorithm>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "mandua/commands.h"

#include "desktop/icons.h"
#include "desktop/language.h"
#include "desktop/names.h"
#include "desktop/theme.h"
#ifdef __WXMSW__
#include "desktop/controls_windows.h"
#endif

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
      // An hour may follow, so the first click only chooses it.
      picker_.Pick(
          CalendarPage(picker_.Month())[static_cast<std::size_t>(cell)]);
      changed();
    });
    Bind(wxEVT_LEFT_DCLICK, [this, changed, accept](wxMouseEvent& event) {
      const int cell = At(event.GetPosition());
      if (cell >= 0) return accept();
      if (cell == kNowhere) return;
      picker_.MoveMonth(cell == kNext ? 1 : -1);
      changed();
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
    UseScaleOf(buffer, this);
    const Theme& colours = Colours();
    buffer.SetBackground(wxBrush(colours.popup));
    buffer.Clear();
    wxGCDC dc(buffer);
    dc.SetFont(GetFont());
    const auto write = [&](const wxString& text, const wxRect& area,
                           const wxColour& colour) {
      dc.SetTextForeground(colour);
      dc.DrawLabel(text, area, wxALIGN_CENTER);
    };
    const auto arrow = [&](int column, bool right, bool hovered) {
      DrawIcon(dc, this, right ? Icon::kRight : Icon::kLeft, Cell(column, 0),
               hovered ? colours.bright : colours.muted);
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

// A row of choices, one click each.
class DateDialog::Chips : public wxWindow {
 public:
  struct Chip {
    wxString label;
    bool on;
    // Whether the keyboard is at it.
    bool at = false;
  };

  // `keys` is whether it takes the keyboard.
  Chips(wxWindow* parent, std::function<std::vector<Chip>()> chips,
        std::function<void(std::size_t)> choose, bool keys)
      : wxWindow(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                 wxBORDER_NONE | (keys ? wxWANTS_CHARS : 0)),
        chips_(std::move(chips)),
        keys_(keys) {
    SetBackgroundStyle(wxBG_STYLE_PAINT);
    // GTK would stop at it.
    SetCanFocus(keys);
    SetFont(UiFont(9.5));
    SetMinSize(wxSize(Px(this, 262), Px(this, 28)));
    SetCursor(wxCursor(wxCURSOR_HAND));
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
      Hover(At(event.GetPosition()));
    });
    Bind(wxEVT_LEAVE_WINDOW, [this](wxMouseEvent&) {
      Hover(kNowhere);
    });
    const auto click = [this, choose](wxMouseEvent& event) {
      if (keys_) SetFocus();
      const std::size_t at = At(event.GetPosition());
      if (at != kNowhere) choose(at);
    };
    Bind(wxEVT_LEFT_DOWN, click);
    Bind(wxEVT_LEFT_DCLICK, click);
  }

  bool AcceptsFocus() const override { return keys_; }

  // Each as wide as its text, in as many lines as they need in that width.
  void Flow(int width) {
    flow_ = width;
    const auto areas = Areas(chips_().size());
    const int right = areas.empty() ? 0 : areas.back().GetRight();
    const int bottom = areas.empty() ? Px(this, 28) : areas.back().GetBottom();
    int widest = right;
    for (const wxRect& area : areas) widest = std::max(widest, area.GetRight());
    SetMinSize(wxSize(widest + 1, bottom + 1));
  }

 private:
  static constexpr std::size_t kNowhere = static_cast<std::size_t>(-1);

  [[nodiscard]] std::vector<wxRect> Areas(std::size_t of) const {
    std::vector<wxRect> areas;
    const int gap = Px(this, 6);
    if (flow_ == 0) {
      const wxSize size = GetClientSize();
      const int count = static_cast<int>(of);
      const int width = (size.x - (count - 1) * gap) / std::max(count, 1);
      for (int i = 0; i < count; ++i) {
        areas.emplace_back(i * (width + gap), 0, width, size.y);
      }
      return areas;
    }
    const int height = Px(this, 28);
    int x = 0;
    int y = 0;
    for (const Chip& chip : chips_()) {
      const int width = GetTextExtent(chip.label).x + 2 * Px(this, 9);
      if (x > 0 && x + width > flow_) {
        x = 0;
        y += height + gap;
      }
      areas.emplace_back(x, y, width, height);
      x += width + gap;
    }
    return areas;
  }

  [[nodiscard]] std::size_t At(const wxPoint& point) const {
    const auto areas = Areas(chips_().size());
    for (std::size_t i = 0; i < areas.size(); ++i) {
      if (areas[i].Contains(point)) return i;
    }
    return kNowhere;
  }

  void Hover(std::size_t at) {
    if (at == hover_) return;
    hover_ = at;
    Refresh();
  }

  void Paint() {
    wxAutoBufferedPaintDC buffer(this);
    UseScaleOf(buffer, this);
    const Theme& colours = Colours();
    buffer.SetBackground(wxBrush(colours.popup));
    buffer.Clear();
    wxGCDC dc(buffer);
    dc.SetFont(GetFont());
    const auto chips = chips_();
    const auto areas = Areas(chips.size());
    for (std::size_t i = 0; i < chips.size(); ++i) {
      const bool on = chips[i].on;
      // Where the keyboard is is told by a line around it.
      const bool here = chips[i].at && HasFocus();
      dc.SetPen(here ? wxPen(colours.bright, Px(this, 2))
                : on ? *wxTRANSPARENT_PEN
                     : wxPen(colours.outline));
      dc.SetBrush(wxBrush(on            ? colours.accent
                          : i == hover_ ? colours.raised
                                        : colours.popup));
      wxRect area = areas[i];
      if (here) area.Deflate(Px(this, 1));
      dc.DrawRoundedRectangle(area, Px(this, 6));
      dc.SetTextForeground(on ? colours.surface : colours.text);
      dc.DrawLabel(chips[i].label, area, wxALIGN_CENTER);
    }
  }

  std::function<std::vector<Chip>()> chips_;
  bool keys_;
  // The width to fill with lines, or 0 for one line of equal ones.
  int flow_ = 0;
  std::size_t hover_ = kNowhere;
};

DateDialog::DateDialog(wxWindow* parent, const Moment& now,
                       const std::optional<Due>& before)
    : Popup(parent, Tr("Set date")), picker_(now, before) {
  SetBackgroundColour(Colours().outline);
  auto* panel = new wxPanel(this);
  panel->SetBackgroundColour(Colours().popup);
  body_ = new wxScrolledWindow(panel, wxID_ANY, wxDefaultPosition,
                               wxDefaultSize, wxVSCROLL | wxBORDER_NONE);
  body_->SetBackgroundColour(Colours().popup);
  body_->SetScrollRate(0, 1);
  glide_ = std::make_unique<Glide>(body_, ScrolledTarget(body_));
#ifdef __WXGTK__
  // One that hides would not tell that there is more.
  gtk_scrolled_window_set_overlay_scrolling(
      GTK_SCROLLED_WINDOW(body_->m_widget), FALSE);
#endif
  query_ = new wxTextCtrl(body_, wxID_ANY, "");
  query_->SetFont(UiFont(12));
  auto* hint = new wxStaticText(
      body_, wxID_ANY, Tr("Type a date, such as fri 9pm, in 3 days or 14 jan"));
  NameIt(query_, hint);
  hint->SetFont(UiFont(9.5));
  hint->SetForegroundColour(Colours().muted);
  list_ = new NoteList(body_, &Theme::popup);
  NameIt(list_, Tr("Results"));
  list_->SetHandlers({nullptr,
                      [this](const ListItem& item) {
                        picker_.Select(
                            static_cast<std::size_t>(wxAtoi(item.key)));
                        Accept();
                      },
                      nullptr, nullptr});
  calendar_ = new Calendar(
      body_, picker_,
      [this] {
        ShowPicked();
      },
      [this] {
        Accept();
      });
  auto* label = new wxStaticText(body_, wxID_ANY, Tr("Time"));
  label->SetFont(UiFont(10.5));
  time_ = new wxTextCtrl(body_, wxID_ANY, Utf(picker_.Time()));
  time_->SetFont(UiFont(10.5));
  NameIt(calendar_, Tr("Calendar"));
  time_->SetHint(Tr("none"));
  NameIt(time_, label);

  hours_ = new Chips(
      body_,
      [this] {
        std::vector<Chips::Chip> chips;
        for (const DayTime time : kUsualTimes) {
          chips.push_back({Utf(WriteTime(time)), picker_.ChosenTime() == time});
        }
        return chips;
      },
      [this](std::size_t at) {
        picker_.ToggleTime(kUsualTimes[at]);
        ShowTime();
      },
      /*keys=*/false);
  remind_label_ = new wxStaticText(body_, wxID_ANY, Tr("Remind"));
  remind_label_->SetFont(UiFont(10.5));
  remind_ = new Chips(
      body_,
      [this] {
        std::vector<Chips::Chip> chips;
        for (const auto& one : picker_.Reminders()) {
          chips.push_back(
              {Utf(one.label), one.chosen, chips.size() == picker_.RemindAt()});
        }
        if (!chips.empty()) {
          chips.push_back({Tr("Add..."), picker_.Adding().has_value(),
                           chips.size() == picker_.RemindAt()});
        }
        return chips;
      },
      [this](std::size_t at) {
        picker_.ToggleRemind(at);
        ShowAdding();
      },
      /*keys=*/true);
  NameIt(remind_, remind_label_);
  adding_ = new wxPanel(body_);
  adding_->SetBackgroundColour(Colours().popup);
  count_ = new wxTextCtrl(adding_, wxID_ANY, "", wxDefaultPosition,
                          wxSize(Px(this, 64), -1));
  NameIt(count_, remind_label_->GetLabel());
  count_->SetFont(UiFont(10.5));
  count_->SetMaxLength(3);
  units_ = new Chips(
      adding_,
      [this] {
        std::vector<Chips::Chip> chips;
        for (const RemindUnit unit : picker_.Units()) {
          chips.push_back({Utf(UnitName(unit)), unit == picker_.Unit()});
        }
        return chips;
      },
      [this](std::size_t at) {
        picker_.SetUnit(picker_.Units()[at]);
        units_->Refresh();
      },
      /*keys=*/false);
  before_ = new wxStaticText(adding_, wxID_ANY, "");
  before_->SetFont(UiFont(9.5));
  before_->SetForegroundColour(Colours().muted);
  add_ = new wxButton(adding_, wxID_ANY, Tr("Add"));
  add_->SetFont(UiFont(9.5));
  add_->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    AddRemind();
  });
  auto* adding = new wxBoxSizer(wxHORIZONTAL);
  adding->Add(count_, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, Px(this, 8));
  adding->Add(units_, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, Px(this, 8));
  adding->Add(before_, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, Px(this, 8));
  adding->Add(add_, 0, wxALIGN_CENTER_VERTICAL);
  adding_->SetSizer(adding);
  adding_->Hide();
  auto* line = new wxWindow(panel, wxID_ANY, wxDefaultPosition, wxSize(1, 1),
                            wxBORDER_NONE);
  line->SetCanFocus(false);
  line->SetBackgroundColour(Colours().border);
  summary_ = new wxStaticText(panel, wxID_ANY, "", wxDefaultPosition,
                              wxDefaultSize, wxST_NO_AUTORESIZE);
  summary_->SetFont(UiFont(10.5, wxFONTWEIGHT_BOLD));
  set_ = new wxButton(panel, wxID_ANY,
                      Tr(CommandTitle(CommandId::kSetDate)).BeforeFirst('.'));
  set_->SetFont(UiFont(10.5));
  set_->SetMinSize(wxSize(Px(this, 110), Px(this, 34)));
  set_->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    Accept();
  });

  auto* hour = new wxBoxSizer(wxHORIZONTAL);
  hour->Add(label, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, Px(this, 12));
  hour->Add(time_, 1, wxALIGN_CENTER_VERTICAL);
  auto* right = new wxBoxSizer(wxVERTICAL);
  right->Add(calendar_, 0, wxEXPAND);
  right->Add(hour, 0, wxEXPAND | wxTOP, Px(this, 10));
  right->Add(hours_, 0, wxEXPAND | wxTOP, Px(this, 8));
  auto* middle = new wxBoxSizer(wxHORIZONTAL);
  middle->Add(list_, 1, wxEXPAND);
  middle->Add(right, 0, wxEXPAND | wxLEFT | wxRIGHT, Px(this, 12));
  auto* remind = new wxBoxSizer(wxHORIZONTAL);
  remind->Add(remind_label_, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT,
              Px(this, 12));
  remind->Add(remind_, 1, wxALIGN_CENTER_VERTICAL);
  remind_->Flow(Px(this, kWidth - 26) - remind_label_->GetBestSize().x -
                Px(this, 12));
  auto* bottom = new wxBoxSizer(wxHORIZONTAL);
  bottom->Add(summary_, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, Px(this, 12));
  bottom->Add(set_, 0, wxALIGN_CENTER_VERTICAL);
  auto* rows = new wxBoxSizer(wxVERTICAL);
  rows->Add(query_, 0, wxEXPAND | wxALL, Px(this, 10));
  rows->Add(hint, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, Px(this, 12));
  rows->Add(middle, 1, wxEXPAND);
  rows->Add(remind, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, Px(this, 12));
  rows->Add(adding_, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, Px(this, 12));
  body_->SetSizer(rows);
  auto* inner = new wxBoxSizer(wxVERTICAL);
  inner->Add(body_, 1, wxEXPAND);
  inner->Add(line, 0, wxEXPAND | wxTOP, Px(this, 12));
  inner->Add(bottom, 0, wxEXPAND | wxALL, Px(this, 12));
  panel->SetSizer(inner);
  auto* outer = new wxBoxSizer(wxVERTICAL);
  outer->Add(panel, 1, wxEXPAND | wxALL, 1);
  SetSizer(outer);
#ifdef __WXMSW__
  SizeControls(this);
#endif
  const wxRect frame = parent->GetScreenRect();
  const int width = Px(this, kWidth);
  SetSize(wxRect(frame.x + (frame.width - width) / 2, frame.y + Px(this, 90),
                 width, GetSize().y));
  FitScreen();

  query_->Bind(wxEVT_TEXT, [this](wxCommandEvent&) {
    picker_.SetQuery(query_->GetValue().utf8_string());
    ShowRows();
  });
  time_->Bind(wxEVT_TEXT, [this](wxCommandEvent&) {
    picker_.SetTime(time_->GetValue().utf8_string());
    time_->SetForegroundColour(picker_.TimeIsValid() ? Colours().text
                                                     : Colours().warning);
    ShowPicked();
  });
  count_->Bind(wxEVT_TEXT, [this](wxCommandEvent&) {
    picker_.SetCount(count_->GetValue().utf8_string());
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
  follow(remind_, Part::kRemind);
  follow(count_, Part::kRemind);
  Bind(wxEVT_CHAR_HOOK, &DateDialog::HandleKey, this);
  ShowRows();
  query_->SetFocus();
}

void DateDialog::FitScreen() {
  const int wanted = body_->GetSizer()->CalcMin().y;
  body_->SetMinSize(wxSize(-1, wanted));
  const wxRect screen = wxDisplay(GetParent()).GetClientArea();
  const int least = Px(this, 8);
  const int height = std::min(GetBestSize().y, screen.height - 2 * least);
  const bool scrolls = height < GetBestSize().y;
  body_->SetMinSize(wxSize(-1, 1));
  const wxPoint place = GetPosition();
  const int top = std::clamp(
      place.y, screen.y + least,
      std::max(screen.y + least, screen.GetBottom() + 1 - least - height));
  const int bar =
      scrolls ? wxSystemSettings::GetMetric(wxSYS_VSCROLL_X, body_) : 0;
  const int width = std::min(Px(this, kWidth) + bar, screen.width);
  const int left = std::clamp(place.x, screen.x, screen.GetRight() + 1 - width);
  const wxRect area(left, top, width, height);
  if (area != GetRect()) SetSize(area);
  Layout();
  body_->SetVirtualSize(-1, wanted);
  body_->Layout();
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
  hours_->Refresh();
  // Without a date there is nothing to remind of.
  remind_label_->SetForegroundColour(
      picker_.Reminders().empty() ? Colours().muted : Colours().text);
  remind_->Refresh();
  // Also when the hour goes, or the date.
  const bool adding = picker_.Adding().has_value();
  units_->Flow(Px(this, kWidth));
  units_->Refresh();
  before_->SetLabelText(Utf(picker_.AddingHint()));
  adding_->Show(adding);
  remind_->Flow(Px(this, kWidth - 26) - remind_label_->GetBestSize().x -
                Px(this, 12));
  adding_->Layout();
  FitScreen();
  const bool valid = picker_.Answer().has_value();
  summary_->SetForegroundColour(valid ? Colours().bright : Colours().warning);
  summary_->SetLabelText(Utf(picker_.Summary()));
  set_->Enable(valid);
}

void DateDialog::ShowTime() {
  time_->ChangeValue(Utf(picker_.Time()));
  time_->SetForegroundColour(Colours().text);
  if (picker_.Where() == Part::kTime) time_->SelectAll();
  ShowPicked();
}

void DateDialog::ShowAdding() {
  const auto adding = picker_.Adding();
  if (adding) count_->ChangeValue(Utf(adding->count));
  ShowPicked();
  Go(Part::kRemind);
}

void DateDialog::AddRemind() {
  picker_.Add();
  ShowAdding();
}

bool DateDialog::HandleAdding(int key) {
  switch (key) {
    case WXK_ESCAPE:
      picker_.StopAdding();
      ShowAdding();
      return true;
    case WXK_RETURN:
    case WXK_NUMPAD_ENTER:
      AddRemind();
      return true;
    case WXK_UP:
    case WXK_DOWN:
      picker_.StepCount(key == WXK_UP ? 1 : -1);
      ShowAdding();
      return true;
    case WXK_LEFT:
    case WXK_RIGHT:
      picker_.StepUnit(key == WXK_LEFT ? -1 : 1);
      units_->Refresh();
      return true;
    default:
      return false;
  }
}

void DateDialog::Go(Part part) {
  if (part == Part::kList) {
    query_->SetFocus();
  } else if (part == Part::kCalendar) {
    calendar_->SetFocus();
  } else if (part == Part::kRemind && picker_.Adding()) {
    count_->SetFocus();
    count_->SelectAll();
  } else if (part == Part::kRemind) {
    remind_->SetFocus();
  } else {
    time_->SetFocus();
    time_->SelectAll();
  }
}

void DateDialog::Accept() {
  if (picker_.Adding() && !picker_.Add()) return Go(Part::kRemind);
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
  const auto remind = [&](int step) {
    picker_.StepRemind(step);
    ShowPicked();
  };
  const auto move = [&](int days) {
    picker_.MoveDay(days);
    ShowPicked();
  };
  if (count_->HasFocus() && picker_.Adding() &&
      HandleAdding(event.GetKeyCode())) {
    return;
  }
  // Enter there presses it.
  if (add_->HasFocus() && event.GetKeyCode() == WXK_RETURN) return AddRemind();
  switch (event.GetKeyCode()) {
    case WXK_ESCAPE:
      return EndModal(wxID_CANCEL);
    case WXK_RETURN:
    case WXK_NUMPAD_ENTER:
      return Accept();
    case WXK_TAB: {
      const int step = event.ShiftDown() ? 3 : 1;
      const auto next = [step](Part from) {
        return static_cast<Part>((static_cast<int>(from) + step) % 4);
      };
      const Part to = next(part);
      return Go(to == Part::kRemind && picker_.Reminders().empty() ? next(to)
                                                                   : to);
    }
    case WXK_PAGEUP:
    case WXK_PAGEDOWN:
      picker_.MoveMonth(event.GetKeyCode() == WXK_PAGEUP ? -1 : 1);
      return ShowPicked();
    case WXK_UP:
    case WXK_DOWN: {
      const int step = event.GetKeyCode() == WXK_UP ? -1 : 1;
      if (calendar) return move(step * kDays);
      if (part == Part::kRemind) return remind(step);
      if (part == Part::kTime) {
        picker_.StepTime(step);
        return ShowTime();
      }
      picker_.Step(step);
      return ShowPicked();
    }
    case WXK_LEFT:
    case WXK_RIGHT:
      if (part == Part::kRemind) {
        return remind(event.GetKeyCode() == WXK_LEFT ? -1 : 1);
      }
      if (!calendar) return event.Skip();
      return move(event.GetKeyCode() == WXK_LEFT ? -1 : 1);
    case WXK_SPACE:
      if (part != Part::kRemind || count_->HasFocus()) return event.Skip();
      picker_.ToggleRemind(picker_.RemindAt());
      return ShowAdding();
    case WXK_DELETE:
      if (part != Part::kList || !query_->IsEmpty()) return event.Skip();
      answer_ = DateAnswer{};
      return EndModal(wxID_OK);
    default:
      event.Skip();
  }
}

}  // namespace mandua::gui
