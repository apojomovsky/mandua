// The menus of Windows in our colours, which it only offers for its own.

#include <windows.h>
#include <wx/dcmemory.h>
#include <wx/graphics.h>
#include <wx/menu.h>
#include <wx/msw/dc.h>
// After the one that it needs.
#include <commctrl.h>

#include <iterator>
#include <memory>

#include "desktop/menus.h"
#include "desktop/theme.h"

namespace mandua::gui {
namespace {

constexpr UINT_PTR kPainter = 4;
// The first version of Windows 10 whose menus can be dark.
constexpr DWORD kFirstDark = 18362;

// Between the text of an item and its keys.
constexpr int kGap = 28;

// Something to measure with; menus are measured before they have a window.
wxSize Extent(const wxWindow* window, const wxString& text) {
  wxBitmap one(1, 1);
  wxMemoryDC dc(one);
  UseScaleOf(dc, window);
  dc.SetFont(UiFont(10));
  return dc.GetTextExtent(text);
}

wxString KeysOf(const wxMenuItem& item) {
  return item.GetItemLabel().AfterFirst('\t');
}

const wxWindow* WindowOf(const wxMenuItem& item) {
  return item.GetMenu()->GetWindow();
}

void Measure(const wxMenuItem& item, MEASUREITEMSTRUCT& size) {
  const wxWindow* window = WindowOf(item);
  if (item.IsSeparator()) {
    size.itemHeight = static_cast<UINT>(Px(window, 9));
    return;
  }
  const wxString keys = KeysOf(item);
  int width = Px(window, 30 + 24) + Extent(window, item.GetItemLabelText()).x;
  if (!keys.empty()) width += Px(window, kGap) + Extent(window, keys).x;
  size.itemWidth = static_cast<UINT>(width);
  size.itemHeight = static_cast<UINT>(Px(window, 27));
}

void Draw(const wxMenuItem& item, const DRAWITEMSTRUCT& what) {
  const wxWindow* window = WindowOf(item);
  const Theme& colours = Colours();
  const wxRect whole(what.rcItem.left, what.rcItem.top,
                     what.rcItem.right - what.rcItem.left,
                     what.rcItem.bottom - what.rcItem.top);
  // Whole and at once, so that it does not flicker.
  wxBitmap picture(whole.GetSize());
  wxMemoryDC dc(picture);
  UseScaleOf(dc, window);
  dc.SetBackground(wxBrush(colours.popup));
  dc.Clear();
  const wxRect area(whole.GetSize());
  if (item.IsSeparator()) {
    dc.SetPen(wxPen(colours.border));
    dc.DrawLine(0, area.height / 2, area.width, area.height / 2);
  } else {
    const bool usable = (what.itemState & (ODS_GRAYED | ODS_DISABLED)) == 0;
    const bool chosen = usable && (what.itemState & ODS_SELECTED) != 0;
    if (chosen) {
      dc.SetPen(*wxTRANSPARENT_PEN);
      dc.SetBrush(wxBrush(colours.row));
      wxRect inner = area;
      dc.DrawRoundedRectangle(inner.Deflate(Px(window, 4), 0), Px(window, 6));
    }
    dc.SetFont(UiFont(10));
    const int top = (area.height - dc.GetCharHeight()) / 2;
    dc.SetTextForeground(!usable  ? colours.outline
                         : chosen ? colours.bright
                                  : colours.text);
    dc.DrawText(item.GetItemLabelText(), Px(window, 30), top);
    const wxString keys = KeysOf(item);
    dc.SetTextForeground(usable ? colours.muted : colours.outline);
    dc.DrawText(keys, area.width - Px(window, 14) - dc.GetTextExtent(keys).x,
                top);
    if ((what.itemState & ODS_CHECKED) != 0) {
      const std::unique_ptr<wxGraphicsContext> pen(
          wxGraphicsContext::Create(dc));
      pen->SetPen(wxPen(colours.accent, Px(window, 2)));
      const double middle = area.height / 2.0;
      const double unit = Px(window, 4);
      const double left = Px(window, 12);
      const wxPoint2DDouble tick[] = {{left, middle},
                                      {left + unit * 0.8, middle + unit * 0.8},
                                      {left + unit * 2.4, middle - unit * 0.9}};
      pen->StrokeLines(std::size(tick), tick);
    }
  }
  BitBlt(what.hDC, whole.x, whole.y, whole.width, whole.height,
         static_cast<HDC>(dc.GetHDC()), 0, 0, SRCCOPY);
}

// The line around a menu, which Windows draws white once its items are ours.
void PaintLine(HWND menu) {
  auto* screen = GetWindowDC(menu);
  RECT area;
  GetWindowRect(menu, &area);
  OffsetRect(&area, -area.left, -area.top);
  auto* line = CreateSolidBrush(Colours().outline.GetPixel());
  FrameRect(screen, &area, line);
  DeleteObject(line);
  ReleaseDC(menu, screen);
}

LRESULT CALLBACK PaintAround(HWND menu, UINT message, WPARAM first,
                             LPARAM second, UINT_PTR /*id*/,
                             DWORD_PTR /*data*/) {
  const LRESULT result = DefSubclassProc(menu, message, first, second);
  if (message == WM_NCPAINT) PaintLine(menu);
  return result;
}

LRESULT CALLBACK Paint(HWND window, UINT message, WPARAM first, LPARAM second,
                       UINT_PTR /*id*/, DWORD_PTR /*data*/) {
  if (message == WM_MEASUREITEM) {
    auto& size = *reinterpret_cast<MEASUREITEMSTRUCT*>(second);
    if (size.CtlType == ODT_MENU && size.itemData != 0) {
      Measure(*reinterpret_cast<const wxMenuItem*>(size.itemData), size);
      return TRUE;
    }
  } else if (message == WM_ENTERIDLE && first == MSGF_MENU) {
    // It is on the screen now, in a window that Windows uses for others later.
    auto* menu = reinterpret_cast<HWND>(second);
    if (menu != nullptr) {
      SetWindowSubclass(menu, PaintAround, kPainter, 0);
      PaintLine(menu);
    }
  } else if (message == WM_DRAWITEM) {
    const auto& what = *reinterpret_cast<const DRAWITEMSTRUCT*>(second);
    if (what.CtlType == ODT_MENU && what.itemData != 0) {
      Draw(*reinterpret_cast<const wxMenuItem*>(what.itemData), what);
      return TRUE;
    }
  }
  return DefSubclassProc(window, message, first, second);
}

}  // namespace

void ImproveMenus() {}

void DressMenu(const wxMenu* menu) {
  const auto* window = menu->GetWindow();
  if (window == nullptr) return;
  SetWindowSubclass(window->GetHWND(), Paint, kPainter, 0);
  auto* handle = static_cast<HMENU>(menu->GetHMenu());
  UINT place = 0;
  for (const auto* item : menu->GetMenuItems()) {
    MENUITEMINFOW info{};
    info.cbSize = sizeof(info);
    info.fMask = MIIM_FTYPE | MIIM_DATA;
    GetMenuItemInfoW(handle, place, TRUE, &info);
    info.fType |= MFT_OWNERDRAW;
    info.dwItemData = reinterpret_cast<ULONG_PTR>(item);
    SetMenuItemInfoW(handle, place++, TRUE, &info);
  }
  // Around the items. Windows keeps using it, so it has to outlive the menu.
  static HBRUSH ground = nullptr;
  static wxColour colour;
  if (colour != Colours().popup) {
    colour = Colours().popup;
    // The one before is left alone, as another menu may still have it.
    ground = CreateSolidBrush(colour.GetPixel());
  }
  MENUINFO info{};
  info.cbSize = sizeof(info);
  info.fMask = MIM_BACKGROUND;
  info.hbrBack = ground;
  SetMenuInfo(handle, &info);
}

void DarkenSystem(bool dark) {
  // It tells the real version, unlike others.
  using Version = LONG(WINAPI*)(OSVERSIONINFOW*);
  OSVERSIONINFOW version{};
  version.dwOSVersionInfoSize = sizeof(version);
  const auto ask = reinterpret_cast<Version>(reinterpret_cast<void*>(
      GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion")));
  if (ask == nullptr || ask(&version) != 0 ||
      version.dwBuildNumber < kFirstDark) {
    return;
  }
  // Without names, but what other apps use, too. 2 is dark and 3 is light.
  auto* themes =
      LoadLibraryExW(L"uxtheme.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
  if (themes == nullptr) return;
  const auto find = [themes](WORD number) {
    return reinterpret_cast<void*>(
        GetProcAddress(themes, MAKEINTRESOURCEA(number)));
  };
  if (auto* choose = find(135)) {
    reinterpret_cast<int(WINAPI*)(int)>(choose)(dark ? 2 : 3);
  }
  if (auto* renew = find(136)) reinterpret_cast<void(WINAPI*)()>(renew)();
}

}  // namespace mandua::gui
