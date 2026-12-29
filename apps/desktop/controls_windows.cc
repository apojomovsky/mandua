// The fields and buttons of Windows, drawn as those of the app for Linux. They
// stay those of Windows for everything else, such as the keyboard and what
// reads the screen aloud.

#include "desktop/controls_windows.h"

#include <windows.h>
#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/choice.h>
#include <wx/dcclient.h>
#include <wx/dcmemory.h>
#include <wx/graphics.h>
#include <wx/spinctrl.h>
#include <wx/textctrl.h>
#include <wx/toplevel.h>
// After the one that they need.
#include <commctrl.h>
#include <uxtheme.h>

#include <iterator>
#include <memory>

#include "desktop/theme.h"

namespace mandua::gui {
namespace {

constexpr UINT_PTR kPainter = 5;

bool Pointed(HWND window) {
  POINT point;
  RECT area;
  return GetCursorPos(&point) != FALSE &&
         GetWindowRect(window, &area) != FALSE &&
         PtInRect(&area, point) != FALSE;
}

// Two strokes that point up or down, or a tick.
void DrawStrokes(wxGraphicsContext& pen, double x, double y, double unit,
                 double left, double middle, double right) {
  const wxPoint2DDouble points[] = {
      {x - unit, y + left * unit},
      {x - unit * 0.25 * (left == right ? 0 : 1), y + middle * unit},
      {x + unit, y + right * unit}};
  pen.StrokeLines(std::size(points), points);
}

void PaintButton(wxGraphicsContext& pen, const wxButton& button,
                 const wxSize& size) {
  const Theme& colours = Colours();
  const auto* top = wxDynamicCast(
      wxGetTopLevelParent(const_cast<wxButton*>(&button)), wxTopLevelWindow);
  const bool filled = button.GetName() == kMainButton ||
                      (top != nullptr && top->GetDefaultItem() == &button);
  const bool usable = button.IsThisEnabled();
  const bool pointed = usable && Pointed(button.GetHWND());
  const wxColour ground = filled && usable ? colours.accent
                          : pointed        ? colours.row
                                           : colours.raised;
  pen.SetBrush(wxBrush(ground));
  pen.SetPen(wxPen(button.HasFocus()  ? filled ? colours.bright : colours.accent
                   : filled && usable ? colours.accent
                                      : colours.outline));
  pen.DrawRoundedRectangle(0, 0, size.x - 1, size.y - 2, Px(&button, 6));
  pen.SetFont(button.GetFont(), !usable   ? colours.muted
                                : filled  ? colours.surface
                                : pointed ? colours.bright
                                          : colours.text);
  double width = 0;
  double height = 0;
  const wxString text = button.GetLabelText();
  pen.GetTextExtent(text, &width, &height);
  pen.DrawText(text, (size.x - width) / 2, (size.y - height) / 2);
}

void PaintBox(wxGraphicsContext& pen, const wxCheckBox& box,
              const wxSize& size) {
  const Theme& colours = Colours();
  const double side = Px(&box, 15);
  const double top = (size.y - side) / 2;
  const bool on = box.GetValue();
  pen.SetBrush(on ? wxBrush(colours.accent) : *wxTRANSPARENT_BRUSH);
  pen.SetPen(wxPen(on || box.HasFocus() ? colours.accent : colours.muted));
  pen.DrawRoundedRectangle(0, top, side - 1, side - 1, Px(&box, 4));
  if (on) {
    pen.SetPen(wxPen(colours.surface, Px(&box, 2)));
    DrawStrokes(pen, side / 2, top + side / 2, side * 0.24, 0.1, 0.9, -0.8);
  }
  const wxString text = box.GetLabelText();
  if (text.empty()) return;
  double width = 0;
  double height = 0;
  pen.SetFont(box.GetFont(),
              box.IsThisEnabled() ? colours.text : colours.muted);
  pen.GetTextExtent(text, &width, &height);
  pen.DrawText(text, side + Px(&box, 8), (size.y - height) / 2);
}

void PaintChoice(wxGraphicsContext& pen, const wxChoice& choice,
                 const wxSize& size) {
  const Theme& colours = Colours();
  pen.SetBrush(wxBrush(colours.surface));
  pen.SetPen(wxPen(choice.HasFocus() ? colours.accent : colours.outline));
  pen.DrawRoundedRectangle(0, 0, size.x - 1, size.y - 2, Px(&choice, 6));
  double width = 0;
  double height = 0;
  pen.SetFont(choice.GetFont(),
              choice.IsThisEnabled() ? colours.text : colours.muted);
  const wxString text = choice.GetStringSelection();
  pen.GetTextExtent(text, &width, &height);
  const double arrow = Px(&choice, 28);
  pen.PushState();
  pen.Clip(0, 0, size.x - arrow, size.y);
  pen.DrawText(text, Px(&choice, 9), (size.y - height) / 2);
  pen.PopState();
  pen.SetPen(wxPen(colours.muted, Px(&choice, 1)));
  DrawStrokes(pen, size.x - arrow / 2, size.y / 2.0, Px(&choice, 4), -0.5, 0.5,
              -0.5);
}

void PaintSteps(wxGraphicsContext& pen, const wxSpinCtrl& spin,
                const wxSize& size) {
  // The rest of the edge of the field beside it.
  pen.SetPen(wxPen(Colours().outline));
  const wxPoint2DDouble edge[] = {{0, 0},
                                  {size.x - 1.0, 0},
                                  {size.x - 1.0, size.y - 1.0},
                                  {0, size.y - 1.0}};
  pen.StrokeLines(std::size(edge), edge);
  pen.SetPen(wxPen(Colours().muted, Px(&spin, 1)));
  const double unit = Px(&spin, 3);
  DrawStrokes(pen, size.x / 2.0, size.y * 0.27, unit, 0.5, -0.5, 0.5);
  DrawStrokes(pen, size.x / 2.0, size.y * 0.73, unit, -0.5, 0.5, -0.5);
}

void Paint(wxWindow& control) {
  PAINTSTRUCT paint;
  auto* window = control.GetHWND();
  auto* screen = BeginPaint(window, &paint);
  RECT area;
  GetClientRect(window, &area);
  const wxSize size(area.right, area.bottom);
  if (size.x > 0 && size.y > 0) {
    // Whole and at once, so that it does not flicker.
    wxBitmap picture(size);
    wxMemoryDC dc(picture);
    UseScaleOf(dc, &control);
    const auto* spin = wxDynamicCast(&control, wxSpinCtrl);
    dc.SetBackground(wxBrush(spin != nullptr
                                 ? Colours().surface
                                 : control.GetParent()->GetBackgroundColour()));
    dc.Clear();
    {
      const std::unique_ptr<wxGraphicsContext> pen(
          wxGraphicsContext::Create(dc));
      if (const auto* button = wxDynamicCast(&control, wxButton)) {
        PaintButton(*pen, *button, size);
      } else if (const auto* box = wxDynamicCast(&control, wxCheckBox)) {
        PaintBox(*pen, *box, size);
      } else if (const auto* choice = wxDynamicCast(&control, wxChoice)) {
        PaintChoice(*pen, *choice, size);
      } else if (spin != nullptr) {
        PaintSteps(*pen, *spin, size);
      }
    }
    BitBlt(screen, 0, 0, size.x, size.y, static_cast<HDC>(dc.GetHDC()), 0, 0,
           SRCCOPY);
  }
  EndPaint(window, &paint);
}

// The edge of a field, which is outside of what it draws itself.
void PaintEdge(HWND window) {
  auto* screen = GetWindowDC(window);
  RECT area;
  GetWindowRect(window, &area);
  RECT inside;
  GetClientRect(window, &inside);
  MapWindowPoints(window, nullptr, reinterpret_cast<POINT*>(&inside), 2);
  OffsetRect(&inside, -area.left, -area.top);
  OffsetRect(&area, -area.left, -area.top);
  ExcludeClipRect(screen, inside.left, inside.top, inside.right, inside.bottom);
  const Theme& colours = Colours();
  auto* ground = CreateSolidBrush(colours.surface.GetPixel());
  FillRect(screen, &area, ground);
  DeleteObject(ground);
  auto* line = CreateSolidBrush(
      (GetFocus() == window ? colours.accent : colours.outline).GetPixel());
  FrameRect(screen, &area, line);
  DeleteObject(line);
  ReleaseDC(window, screen);
}

// Its text is in the middle, as the field is higher than it.
void CentreText(HWND window, RECT& inside) {
  auto* screen = GetDC(window);
  auto* before = SelectObject(screen, reinterpret_cast<HGDIOBJ>(SendMessageW(
                                          window, WM_GETFONT, 0, 0)));
  TEXTMETRICW text{};
  GetTextMetricsW(screen, &text);
  SelectObject(screen, before);
  ReleaseDC(window, screen);
  const LONG spare = inside.bottom - inside.top - text.tmHeight;
  if (spare <= 0) return;
  inside.top += spare / 2;
  inside.bottom -= spare - spare / 2;
}

LRESULT CALLBACK PaintField(HWND window, UINT message, WPARAM first,
                            LPARAM second, UINT_PTR /*id*/,
                            DWORD_PTR /*data*/) {
  // Windows would draw its own edge first.
  if (message == WM_NCPAINT) {
    PaintEdge(window);
    return 0;
  }
  const LRESULT result = DefSubclassProc(window, message, first, second);
  const bool one_line =
      (GetWindowLongPtrW(window, GWL_STYLE) & ES_MULTILINE) == 0;
  if (message == WM_NCCALCSIZE && one_line) {
    // Both kinds of this message begin with the area.
    CentreText(window, *reinterpret_cast<RECT*>(second));
  }
  // What is over and under the text is also the field.
  if (message == WM_NCHITTEST && one_line && result != HTNOWHERE) {
    return HTCLIENT;
  }
  if (message == WM_SETFOCUS || message == WM_KILLFOCUS) {
    PaintEdge(window);
  }
  return result;
}

// Lists and buttons are as high as those of the app for Linux.
int ControlHeight(const wxWindow* window) {
  return Px(window, 34);
}

// Windows gives a list its own height again each time that it is resized.
void KeepHeight(HWND window, const wxWindow* list) {
  // What is around the text, whatever the scale.
  constexpr int kEdges = 6;
  const LRESULT wanted = ControlHeight(list) - kEdges;
  static bool busy = false;
  if (busy || SendMessageW(window, CB_GETITEMHEIGHT, WPARAM(-1), 0) == wanted) {
    return;
  }
  // Doing it resizes the list.
  busy = true;
  SendMessageW(window, CB_SETITEMHEIGHT, WPARAM(-1), wanted);
  busy = false;
}

LRESULT CALLBACK PaintControl(HWND window, UINT message, WPARAM first,
                              LPARAM second, UINT_PTR /*id*/, DWORD_PTR data) {
  switch (message) {
    case WM_PAINT:
      Paint(*reinterpret_cast<wxWindow*>(data));
      return 0;
    case WM_ERASEBKGND:
      return TRUE;
    // Windows draws it at once for these, without asking.
    case WM_SETFOCUS:
    case WM_KILLFOCUS:
    case WM_ENABLE:
    case WM_SETTEXT:
    case WM_LBUTTONDOWN:
    case WM_LBUTTONUP:
    case WM_KEYDOWN:
    case WM_KEYUP:
    case BM_SETSTATE:
    case BM_SETCHECK:
    case BM_SETSTYLE:
    case CB_SETCURSEL: {
      const LRESULT result = DefSubclassProc(window, message, first, second);
      if (IsWindow(window) != FALSE) {
        RedrawWindow(window, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW);
      }
      return result;
    }
    case WM_MOUSEMOVE: {
      TRACKMOUSEEVENT leave{sizeof(leave), TME_LEAVE, window, 0};
      TrackMouseEvent(&leave);
      InvalidateRect(window, nullptr, FALSE);
      break;
    }
    case WM_MOUSELEAVE:
      InvalidateRect(window, nullptr, FALSE);
      break;
    case WM_WINDOWPOSCHANGED:
    case WM_SETFONT: {
      const LRESULT result = DefSubclassProc(window, message, first, second);
      const auto* list =
          wxDynamicCast(reinterpret_cast<wxWindow*>(data), wxChoice);
      if (list != nullptr) KeepHeight(window, list);
      return result;
    }
    default:
      break;
  }
  return DefSubclassProc(window, message, first, second);
}

void PaintAsField(HWND window) {
  // With a theme, Windows draws the edge again whenever the mouse goes over it.
  SetWindowTheme(window, L"", L"");
  SetWindowSubclass(window, PaintField, kPainter, 0);
  SetWindowPos(window, nullptr, 0, 0, 0, 0,
               SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE |
                   SWP_FRAMECHANGED);
}

// Only those of Windows itself have a dark kind.
void DressBars(HWND window) {
  const bool dark = Colours().surface.GetLuminance() < 0.5;
  SetWindowTheme(window, dark ? L"DarkMode_Explorer" : L"Explorer", nullptr);
}

}  // namespace

void SizeControls(wxWindow* window) {
  // Those of Windows are lower than those of the app for Linux.
  int height = 0;
  if (wxDynamicCast(window, wxButton) != nullptr ||
      wxDynamicCast(window, wxChoice) != nullptr) {
    height = ControlHeight(window);
  } else if (wxDynamicCast(window, wxSpinCtrl) != nullptr ||
             (wxDynamicCast(window, wxTextCtrl) != nullptr &&
              !window->HasFlag(wxTE_MULTILINE | wxBORDER_NONE))) {
    height = Px(window, 32);
  }
  if (height > 0) window->SetMinSize(wxSize(window->GetMinWidth(), height));
  for (auto* child : window->GetChildren()) {
    if (!child->IsTopLevel()) SizeControls(child);
  }
}

void DressControl(wxWindow* window) {
  auto* handle = window->GetHWND();
  if (wxDynamicCast(window, wxButton) != nullptr ||
      wxDynamicCast(window, wxCheckBox) != nullptr ||
      wxDynamicCast(window, wxChoice) != nullptr ||
      wxDynamicCast(window, wxSpinCtrl) != nullptr) {
    SetWindowSubclass(handle, PaintControl, kPainter,
                      reinterpret_cast<DWORD_PTR>(window));
    // The number is in a field beside its arrows.
    if (wxDynamicCast(window, wxSpinCtrl) != nullptr) {
      auto* field =
          reinterpret_cast<HWND>(SendMessageW(handle, UDM_GETBUDDY, 0, 0));
      if (field != nullptr) {
        PaintAsField(field);
        RedrawWindow(field, nullptr, nullptr, RDW_INVALIDATE | RDW_FRAME);
      }
    }
  } else if (wxDynamicCast(window, wxTextCtrl) != nullptr) {
    if (!window->HasFlag(wxBORDER_NONE)) {
      PaintAsField(handle);
    }
  } else {
    DressBars(handle);
  }
  RedrawWindow(handle, nullptr, nullptr, RDW_INVALIDATE | RDW_FRAME);
}

}  // namespace mandua::gui
