// The row over everything on Windows, where all of it is drawn here.

#include <windows.h>
#include <wx/dcbuffer.h>
#include <wx/dcclient.h>
#include <wx/menu.h>
#include <wx/tooltip.h>
// After the one that they need.
#include <commctrl.h>
#include <dwmapi.h>
#include <windowsx.h>

#include <algorithm>
#include <cstddef>
#include <utility>

#include "desktop/language.h"
#include "desktop/logo.h"
#include "desktop/theme.h"
#include "desktop/top_row.h"

namespace mandua::gui {
namespace {

constexpr UINT_PTR kFrameWatcher = 2;
constexpr UINT_PTR kRowWatcher = 3;
// Newer than some headers: whether the frame is dark, and the colours of the
// title bar of Windows 11. Older ones ignore them.
constexpr DWORD kDarkFrame = 20;
constexpr DWORD kCaptionColour = 35;
constexpr DWORD kCaptionTextColour = 36;

int EdgeOf(HWND window) {
  const UINT dpi = GetDpiForWindow(window);
  return GetSystemMetricsForDpi(SM_CYSIZEFRAME, dpi) +
         GetSystemMetricsForDpi(SM_CXPADDEDBORDER, dpi);
}

HMENU HandleOf(const wxMenu* menu) {
  return static_cast<HMENU>(menu->GetHMenu());
}

void ColourFrame(HWND window) {
  const Theme& colours = Colours();
  const BOOL dark = colours.surface.GetLuminance() < 0.5 ? TRUE : FALSE;
  DwmSetWindowAttribute(window, kDarkFrame, &dark, sizeof(dark));
  const COLORREF back = colours.sidebar.GetPixel();
  DwmSetWindowAttribute(window, kCaptionColour, &back, sizeof(back));
  const COLORREF text = colours.muted.GetPixel();
  DwmSetWindowAttribute(window, kCaptionTextColour, &text, sizeof(text));
}

}  // namespace

struct TopRow::Parts {
  enum class Kind { kNone, kMenu, kPlace, kButton, kWindow };
  // Something that can be pressed.
  struct Item {
    Kind kind = Kind::kNone;
    std::size_t index = 0;
    wxRect area;
    bool operator==(const Item& other) const {
      return kind == other.kind && index == other.index;
    }
  };

  wxFrame* frame = nullptr;
  wxWindow* row = nullptr;
  bool in_title_bar = false;
  std::vector<Place> places;
  std::vector<std::size_t> counts;
  std::size_t place = 0;
  std::vector<Button> buttons;
  std::vector<bool> on;
  bool buttons_shown = true;
  std::vector<Item> items;
  // The box around the places.
  wxRect middle;
  bool named = true;
  Item under;
  Item pressed;
  // The menu that is open, and the one to open next; -1 if none.
  int open = -1;
  int next = -1;
  // What is chosen in it, to tell its own arrows from ours.
  HMENU chosen_in = nullptr;
  bool chosen_opens = false;
  // Where the pointer was, as Windows also tells of it when it is still.
  POINT last = {};

  // Which one listens to the messages of an open menu.
  static Parts* tracking;

  HWND Frame() const { return frame->GetHWND(); }
  bool Full() const { return IsZoomed(Frame()) != FALSE; }
  int MenuCount() const {
    return in_title_bar ? static_cast<int>(frame->GetMenuBar()->GetMenuCount())
                        : 0;
  }
  wxString Label(std::size_t i) const { return named ? places[i].name : ""; }
  wxString Count(std::size_t i) const {
    return counts[i] == 0 ? wxString() : wxString::Format("%zu", counts[i]);
  }

  int WidthOf(wxDC& dc, std::size_t i) const;
  void Lay(wxDC& dc);
  void Lay() {
    wxClientDC dc(row);
    Lay(dc);
  }
  void Paint();
  Item At(const wxPoint& point) const;
  wxString HintOf(const Item& item) const;
  void Point(const Item& item);
  void Press(const Item& item);
  void Release(const Item& item);

  void OpenMenus(int first);
  // The menu that a key opens; -1 if none.
  int MenuFor(const wxKeyEvent& event) const;
  static LRESULT CALLBACK WatchMenu(int code, WPARAM first, LPARAM second);
  bool Steer(const MSG& message);

  LRESULT ResizeFrame(WPARAM first, LPARAM second) const;
  LRESULT FindPart(LPARAM second) const;
  static LRESULT CALLBACK WatchFrame(HWND window, UINT message, WPARAM first,
                                     LPARAM second, UINT_PTR id,
                                     DWORD_PTR data);
  static LRESULT CALLBACK WatchRow(HWND window, UINT message, WPARAM first,
                                   LPARAM second, UINT_PTR id, DWORD_PTR data);
};

TopRow::Parts* TopRow::Parts::tracking = nullptr;

int TopRow::Parts::WidthOf(wxDC& dc, std::size_t i) const {
  int width = Px(row, 36);
  if (named) width += Px(row, 6) + dc.GetTextExtent(places[i].name).x;
  if (counts[i] > 0) width += Px(row, 6) + dc.GetTextExtent(Count(i)).x;
  return width;
}

void TopRow::Parts::Lay(wxDC& dc) {
  const wxSize size = row->GetClientSize();
  dc.SetFont(UiFont(10));
  items.clear();
  const int high = Px(row, 28);
  const int top = (size.y - high) / 2;
  int left = 0;
  int right = size.x;
  if (in_title_bar) {
    left = Px(row, 12 + 28 + 8);
    for (int i = 0; i < MenuCount(); ++i) {
      const auto menu = static_cast<std::size_t>(i);
      const int width =
          dc.GetTextExtent(frame->GetMenuBar()->GetMenuLabelText(menu)).x +
          Px(row, 16);
      items.push_back({Kind::kMenu, menu, {left, top, width, high}});
      left += width;
    }
    // Up to the corner, where the pointer ends when it is thrown there.
    const int wide = Px(row, 40);
    for (std::size_t i = 3; i-- > 0;) {
      right -= wide;
      items.push_back({Kind::kWindow, i, {right, 0, wide, size.y}});
    }
    right -= Px(row, 4);
    for (std::size_t i = buttons.size(); buttons_shown && i-- > 0;) {
      right -= high;
      items.push_back({Kind::kButton, i, {right, top, high, high}});
      right -= Px(row, 2);
    }
  }
  const int around = Px(row, 2);
  int whole = 0;
  for (const bool names : {true, false}) {
    named = names;
    whole = 2 * around;
    for (std::size_t i = 0; i < places.size(); ++i) whole += WidthOf(dc, i);
    if (left + whole + Px(row, 16) <= right) break;
  }
  // In the middle of the window, unless something is there.
  const int start =
      std::clamp((size.x - whole) / 2, left, std::max(left, right - whole));
  middle = {start, top, whole, high};
  int at = start + around;
  for (std::size_t i = 0; i < places.size(); ++i) {
    const int width = WidthOf(dc, i);
    items.push_back(
        {Kind::kPlace, i, {at, top + around, width, high - 2 * around}});
    at += width;
  }
}

void TopRow::Parts::Paint() {
  wxAutoBufferedPaintDC dc(row);
  UseScaleOf(dc, row);
  Lay(dc);
  const Theme& colours = Colours();
  dc.SetBackground(wxBrush(colours.sidebar));
  dc.Clear();
  if (in_title_bar) {
    const int side = Px(row, 28);
    dc.DrawBitmap(Logo(28).GetBitmap(wxSize(side, side)), Px(row, 12),
                  // It is three quarters as tall as its square.
                  (row->GetClientSize().y - side * 3 / 4) / 2,
                  /*useMask=*/true);
  }
  dc.SetPen(wxPen(colours.border));
  dc.SetBrush(wxBrush(colours.surface));
  dc.DrawRoundedRectangle(middle, Px(row, 8));
  dc.SetPen(*wxTRANSPARENT_PEN);
  for (const Item& item : items) {
    const wxRect& area = item.area;
    const bool pointed = item == under && open < 0;
    const auto fill = [&](const wxColour& colour) {
      dc.SetBrush(wxBrush(colour));
      dc.DrawRoundedRectangle(area, Px(row, 6));
    };
    const auto write = [&](const wxString& text, int x,
                           const wxColour& colour) {
      dc.SetTextForeground(colour);
      dc.DrawText(text, x, area.y + (area.height - dc.GetCharHeight()) / 2);
      return x + dc.GetTextExtent(text).x;
    };
    switch (item.kind) {
      case Kind::kMenu: {
        const bool shown = open == static_cast<int>(item.index);
        if (shown || pointed) fill(colours.raised);
        write(frame->GetMenuBar()->GetMenuLabelText(item.index),
              area.x + Px(row, 8),
              shown || pointed ? colours.bright : colours.text);
        break;
      }
      case Kind::kPlace: {
        const bool here = item.index == place;
        if (here || pointed) fill(here ? colours.row : colours.raised);
        const int side = Px(row, 16);
        DrawIcon(dc, row, places[item.index].icon,
                 {area.x + Px(row, 10), area.y, side, area.height},
                 here ? colours.accent : colours.muted);
        int x = area.x + Px(row, 10) + side;
        if (named) {
          x = write(places[item.index].name, x + Px(row, 6),
                    here ? colours.bright : colours.muted);
        }
        write(Count(item.index), x + Px(row, 6), colours.muted);
        break;
      }
      case Kind::kButton:
        if (on[item.index] || pointed) fill(colours.raised);
        DrawIcon(dc, row, buttons[item.index].icon, area,
                 on[item.index] ? colours.bright : colours.muted);
        break;
      case Kind::kWindow:
        if (pointed) {
          dc.SetBrush(wxBrush(colours.raised));
          dc.DrawRectangle(area);
        }
        DrawIcon(dc, row,
                 item.index == 0   ? Icon::kMinimize
                 : item.index == 2 ? Icon::kClose
                 : Full()          ? Icon::kRestore
                                   : Icon::kMaximize,
                 area, pointed ? colours.bright : colours.muted);
        break;
      case Kind::kNone:
        break;
    }
  }
}

TopRow::Parts::Item TopRow::Parts::At(const wxPoint& point) const {
  for (const Item& item : items) {
    if (item.area.Contains(point)) return item;
  }
  return {};
}

wxString TopRow::Parts::HintOf(const Item& item) const {
  if (item.kind == Kind::kPlace) return places[item.index].hint;
  if (item.kind == Kind::kButton) return buttons[item.index].hint;
  if (item.kind != Kind::kWindow) return {};
  return item.index == 0   ? Tr("Minimize")
         : item.index == 1 ? Tr("Maximize")
                           : Tr("Close");
}

void TopRow::Parts::Point(const Item& item) {
  if (item == under) return;
  under = item;
  row->SetToolTip(HintOf(item));
  row->Refresh();
}

void TopRow::Parts::Press(const Item& item) {
  pressed = item;
  // As menus do everywhere, on pressing.
  if (item.kind == Kind::kMenu) OpenMenus(static_cast<int>(item.index));
}

void TopRow::Parts::Release(const Item& item) {
  const Item before = std::exchange(pressed, {});
  if (!(item == before)) return;
  // Copies, as what they do may change these.
  if (item.kind == Kind::kPlace) {
    const auto run = places[item.index].run;
    run();
  } else if (item.kind == Kind::kButton) {
    const auto run = buttons[item.index].run;
    run();
  } else if (item.kind == Kind::kWindow) {
    const WPARAM command = item.index == 0   ? SC_MINIMIZE
                           : item.index == 2 ? SC_CLOSE
                           : Full()          ? SC_RESTORE
                                             : SC_MAXIMIZE;
    PostMessageW(Frame(), WM_SYSCOMMAND, command, 0);
  }
}

// Shows a menu until it is closed, and then the one that was asked for
// meanwhile.
void TopRow::Parts::OpenMenus(int first) {
  if (tracking != nullptr) return;
  tracking = this;
  GetCursorPos(&last);
  auto* hook =
      SetWindowsHookExW(WH_MSGFILTER, WatchMenu, nullptr, GetCurrentThreadId());
  next = first;
  while (next >= 0) {
    open = std::exchange(next, -1);
    chosen_in = nullptr;
    Lay();
    row->Refresh();
    row->Update();
    wxRect area;
    for (const Item& item : items) {
      if (item.kind == Kind::kMenu && static_cast<int>(item.index) == open) {
        area = item.area;
      }
    }
    const wxPoint corner = row->ClientToScreen(area.GetBottomLeft());
    // The menus stay those of the menu bar, so what they choose arrives as from
    // there.
    auto* menu =
        HandleOf(frame->GetMenuBar()->GetMenu(static_cast<std::size_t>(open)));
    TrackPopupMenuEx(menu, TPM_LEFTALIGN | TPM_TOPALIGN, corner.x, corner.y + 1,
                     Frame(), nullptr);
  }
  UnhookWindowsHookEx(hook);
  tracking = nullptr;
  open = -1;
  pressed = {};
  Point(At(row->ScreenToClient(wxGetMousePosition())));
  row->Refresh();
}

int TopRow::Parts::MenuFor(const wxKeyEvent& event) const {
  if (event.GetKeyCode() == WXK_F10 && event.GetModifiers() == wxMOD_NONE) {
    return 0;
  }
  if (event.GetModifiers() != wxMOD_ALT) return -1;
  const int key = event.GetKeyCode();
  const wxMenuBar* bar = frame->GetMenuBar();
  int found = -1;
  for (int i = 0; i < MenuCount(); ++i) {
    const auto place = static_cast<std::size_t>(i);
    const wxString letter = bar->GetMenuLabel(place).AfterFirst('&').Left(1);
    if (found < 0 && !letter.empty() && wxToupper(letter[0]) == key) found = i;
    // Shortcuts come first.
    for (const auto* item : bar->GetMenu(place)->GetMenuItems()) {
      if (item->GetItemLabel().AfterFirst('\t') ==
          "Alt+" + wxString(static_cast<wxChar>(key))) {
        return -1;
      }
    }
  }
  return found;
}

LRESULT CALLBACK TopRow::Parts::WatchMenu(int code, WPARAM first,
                                          LPARAM second) {
  if (code == MSGF_MENU && tracking != nullptr &&
      tracking->Steer(*reinterpret_cast<const MSG*>(second))) {
    return TRUE;
  }
  return CallNextHookEx(nullptr, code, first, second);
}

// Goes from menu to menu while one is open. Returns whether that was all.
bool TopRow::Parts::Steer(const MSG& message) {
  const auto go = [this](int to) {
    next = to;
    EndMenu();
  };
  const int count = MenuCount();
  if (message.message == WM_KEYDOWN) {
    auto* top =
        HandleOf(frame->GetMenuBar()->GetMenu(static_cast<std::size_t>(open)));
    const bool inside = chosen_in != nullptr && chosen_in != top;
    if (message.wParam == VK_LEFT && !inside) {
      go((open + count - 1) % count);
      return true;
    }
    if (message.wParam == VK_RIGHT && !inside && !chosen_opens) {
      go((open + 1) % count);
      return true;
    }
    return false;
  }
  if (message.message != WM_MOUSEMOVE && message.message != WM_LBUTTONDOWN) {
    return false;
  }
  const bool still = message.pt.x == last.x && message.pt.y == last.y;
  last = message.pt;
  if (still && message.message == WM_MOUSEMOVE) return false;
  const Item item =
      At(row->ScreenToClient(wxPoint(message.pt.x, message.pt.y)));
  if (item.kind != Kind::kMenu) return false;
  const bool same = static_cast<int>(item.index) == open;
  if (message.message == WM_LBUTTONDOWN) {
    // A second click closes it.
    go(same ? -1 : static_cast<int>(item.index));
    return true;
  }
  if (!same) go(static_cast<int>(item.index));
  return !same;
}

// Leaves the window without the title bar, but with the rest of its frame.
LRESULT TopRow::Parts::ResizeFrame(WPARAM first, LPARAM second) const {
  auto* area = first != FALSE
                   ? &reinterpret_cast<NCCALCSIZE_PARAMS*>(second)->rgrc[0]
                   : reinterpret_cast<RECT*>(second);
  const LONG top = area->top;
  const LRESULT result = DefSubclassProc(Frame(), WM_NCCALCSIZE, first, second);
  // A window that fills the screen is larger than it, by its edges.
  area->top = top + (Full() ? EdgeOf(Frame()) : 0);
  return result;
}

LRESULT TopRow::Parts::FindPart(LPARAM second) const {
  RECT area;
  GetWindowRect(Frame(), &area);
  const int edge = EdgeOf(Frame());
  const int x = GET_X_LPARAM(second);
  if (!Full() && GET_Y_LPARAM(second) < area.top + edge) {
    return x < area.left + 2 * edge     ? HTTOPLEFT
           : x >= area.right - 2 * edge ? HTTOPRIGHT
                                        : HTTOP;
  }
  return HTCAPTION;
}

LRESULT CALLBACK TopRow::Parts::WatchFrame(HWND window, UINT message,
                                           WPARAM first, LPARAM second,
                                           UINT_PTR /*id*/, DWORD_PTR data) {
  auto& parts = *reinterpret_cast<Parts*>(data);
  switch (message) {
    case WM_NCCALCSIZE:
      return parts.ResizeFrame(first, second);
    case WM_NCHITTEST: {
      // The row lets through what is not for it.
      const LRESULT part = DefSubclassProc(window, message, first, second);
      return part == HTCLIENT || part == HTCAPTION ? parts.FindPart(second)
                                                   : part;
    }
    case WM_MENUSELECT: {
      const UINT flags = HIWORD(first);
      if (flags != 0xffff) {
        parts.chosen_in = reinterpret_cast<HMENU>(second);
        parts.chosen_opens = (flags & MF_POPUP) != 0;
      }
      break;
    }
    case WM_SYSCOMMAND:
      if ((first & 0xfff0) != SC_KEYMENU) break;
      // The menu of the window itself.
      if (second == ' ') break;
      // Alt alone does nothing, as on Linux; see MenuFor for the other keys.
      return 0;
    case WM_SIZE:
    case WM_ACTIVATE:
      parts.row->Refresh();
      break;
    default:
      break;
  }
  return DefSubclassProc(window, message, first, second);
}

LRESULT CALLBACK TopRow::Parts::WatchRow(HWND window, UINT message,
                                         WPARAM first, LPARAM second,
                                         UINT_PTR /*id*/, DWORD_PTR data) {
  if (message == WM_NCHITTEST) {
    const auto& parts = *reinterpret_cast<const Parts*>(data);
    const wxPoint screen(GET_X_LPARAM(second), GET_Y_LPARAM(second));
    const bool corner =
        parts.At(parts.row->ScreenToClient(screen)).kind != Kind::kNone;
    RECT area;
    GetWindowRect(parts.Frame(), &area);
    const bool edge =
        !parts.Full() && screen.y < area.top + EdgeOf(parts.Frame());
    if (!corner || edge) return HTTRANSPARENT;
  }
  return DefSubclassProc(window, message, first, second);
}

bool TopRow::FitsTitleBar() {
  return true;
}

TopRow::TopRow(wxFrame* frame, std::vector<Place> places,
               std::vector<Button> buttons, bool in_title_bar)
    : parts_(std::make_unique<Parts>()) {
  Parts& parts = *parts_;
  parts.frame = frame;
  parts.in_title_bar = in_title_bar;
  parts.places = std::move(places);
  parts.counts.resize(parts.places.size());
  parts.buttons = std::move(buttons);
  parts.on.resize(parts.buttons.size());
  auto* row = new wxWindow(frame, wxID_ANY);
  parts.row = row;
  row->SetBackgroundStyle(wxBG_STYLE_PAINT);
  row->Bind(wxEVT_PAINT, [&parts](wxPaintEvent&) {
    parts.Paint();
  });
  row->Bind(wxEVT_SIZE, [&parts](wxSizeEvent& event) {
    parts.Lay();
    parts.row->Refresh();
    event.Skip();
  });
  row->Bind(wxEVT_MOTION, [&parts](wxMouseEvent& event) {
    parts.Point(parts.At(event.GetPosition()));
  });
  row->Bind(wxEVT_LEAVE_WINDOW, [&parts](wxMouseEvent&) {
    parts.Point({});
  });
  for (const auto& type : {wxEVT_LEFT_DOWN, wxEVT_LEFT_DCLICK}) {
    row->Bind(type, [&parts](wxMouseEvent& event) {
      parts.Press(parts.At(event.GetPosition()));
    });
  }
  row->Bind(wxEVT_LEFT_UP, [&parts](wxMouseEvent& event) {
    parts.Release(parts.At(event.GetPosition()));
  });
  if (!in_title_bar) return;
  // The menu bar goes on holding the menus and their keys, but is not shown.
  SetMenu(parts.Frame(), nullptr);
  frame->Bind(wxEVT_CHAR_HOOK, [&parts](wxKeyEvent& event) {
    const int menu = parts.MenuFor(event);
    if (menu < 0) return event.Skip();
    // Once the key was dealt with, as this lasts for as long as the menu.
    parts.row->CallAfter([&parts, menu] {
      parts.OpenMenus(menu);
    });
  });
  const auto data = reinterpret_cast<DWORD_PTR>(&parts);
  SetWindowSubclass(parts.Frame(), Parts::WatchFrame, kFrameWatcher, data);
  SetWindowSubclass(row->GetHWND(), Parts::WatchRow, kRowWatcher, data);
  SetWindowPos(parts.Frame(), nullptr, 0, 0, 0, 0,
               SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER |
                   SWP_NOACTIVATE);
}

TopRow::~TopRow() {
  if (parts_->in_title_bar) {
    RemoveWindowSubclass(parts_->Frame(), Parts::WatchFrame, kFrameWatcher);
    RemoveWindowSubclass(parts_->row->GetHWND(), Parts::WatchRow, kRowWatcher);
  }
  // What it listens to has these parts.
  parts_->row->Destroy();
}

wxWindow* TopRow::Window() const {
  return parts_->row;
}

void TopRow::SetPlace(std::size_t index) {
  if (parts_->place == index) return;
  parts_->place = index;
  parts_->row->Refresh();
}

void TopRow::SetCount(std::size_t index, std::size_t count) {
  if (parts_->counts[index] == count) return;
  parts_->counts[index] = count;
  parts_->Lay();
  parts_->row->Refresh();
}

void TopRow::ShowButtons(bool show) {
  if (parts_->buttons_shown == show) return;
  parts_->buttons_shown = show;
  parts_->Lay();
  parts_->row->Refresh();
}

void TopRow::Fit() {}

void TopRow::SetOn(std::size_t index, bool on) {
  if (parts_->on[index] == on) return;
  parts_->on[index] = on;
  parts_->row->Refresh();
}

void TopRow::Restyle() {
  ColourFrame(parts_->Frame());
  parts_->row->SetMinSize(wxSize(-1, Px(parts_->row, 39)));
  parts_->Lay();
  parts_->row->Refresh();
}

void MatchTitleBar(wxDialog* dialog) {
  ColourFrame(dialog->GetHWND());
}

}  // namespace mandua::gui
