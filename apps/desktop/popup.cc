#include "desktop/popup.h"

#include <wx/dialog.h>
#include <wx/toplevel.h>

#include <algorithm>

#ifdef __WXMSW__
#include <windows.h>
// After the one that it needs.
#include <commctrl.h>
#endif
#ifdef __WXGTK__
#include <gdk/gdkx.h>
#include <gtk/gtk.h>
#endif

namespace mandua::gui {

#ifdef __WXMSW__

namespace {

constexpr UINT_PTR kWatcher = 1;

// The window behind a modal one gets no clicks. Windows only asks it for a
// pointer, and says what for.
LRESULT CALLBACK Watch(HWND window, UINT message, WPARAM first, LPARAM second,
                       UINT_PTR /*id*/, DWORD_PTR data) {
  const auto cause = HIWORD(second);
  if (message == WM_SETCURSOR &&
      static_cast<short>(LOWORD(second)) == HTERROR &&
      (cause == WM_LBUTTONDOWN || cause == WM_RBUTTONDOWN)) {
    auto* popup = reinterpret_cast<wxDialog*>(data);
    popup->CallAfter([popup] {
      if (popup->IsModal()) popup->EndModal(wxID_CANCEL);
    });
    return TRUE;
  }
  return DefSubclassProc(window, message, first, second);
}

HWND Behind(const wxDialog* popup) {
  return wxGetTopLevelParent(popup->GetParent())->GetHWND();
}

}  // namespace

Popup::Popup(wxWindow* parent, const wxString& title)
    : wxDialog(parent, wxID_ANY, title, wxDefaultPosition, wxDefaultSize,
               wxBORDER_NONE) {
  if (parent == nullptr) return;
  SetWindowSubclass(Behind(this), Watch, kWatcher,
                    reinterpret_cast<DWORD_PTR>(static_cast<wxDialog*>(this)));
}

Popup::~Popup() {
  if (GetParent() != nullptr)
    RemoveWindowSubclass(Behind(this), Watch, kWatcher);
}

#elif defined(__WXGTK__)

namespace {

// GTK gives a modal window the clicks that go to the one behind it, but only
// its frame, about which wxWidgets does not tell.
gboolean Press(GtkWidget* frame, GdkEventButton* event, gpointer data) {
  auto* clicked = gtk_get_event_widget(reinterpret_cast<GdkEvent*>(event));
  if (clicked != nullptr && gtk_widget_get_toplevel(clicked) == frame) {
    return FALSE;
  }
  auto* popup = static_cast<wxDialog*>(data);
  if (popup->IsModal()) popup->EndModal(wxID_CANCEL);
  return TRUE;
}

// The desktop gives the keyboard to a new window only if the last key was meant
// for the app, which it may doubt when a pop-up has just closed. The time of
// the moment settles it.
gboolean TakeKeyboard(GtkWidget* window, GdkEvent*, gpointer) {
  auto* surface = gtk_widget_get_window(window);
  if (GDK_IS_X11_WINDOW(surface)) {
    gtk_window_present_with_time(GTK_WINDOW(window),
                                 gdk_x11_get_server_time(surface));
  }
  return FALSE;
}

}  // namespace

Popup::Popup(wxWindow* parent, const wxString& title)
    : wxDialog(parent, wxID_ANY, title, wxDefaultPosition, wxDefaultSize,
               wxBORDER_NONE) {
  auto* data = static_cast<wxDialog*>(this);
  g_signal_connect(GetHandle(), "button-press-event", G_CALLBACK(Press), data);
  g_signal_connect(GetHandle(), "map-event", G_CALLBACK(TakeKeyboard), data);
}

Popup::~Popup() {
  g_signal_handlers_disconnect_by_data(GetHandle(),
                                       static_cast<wxDialog*>(this));
}

#else

Popup::Popup(wxWindow* parent, const wxString& title)
    : wxDialog(parent, wxID_ANY, title, wxDefaultPosition, wxDefaultSize,
               wxBORDER_NONE) {}

Popup::~Popup() = default;

#endif

namespace {

int open_menus = 0;

}  // namespace

MenuOpen::MenuOpen() {
  ++open_menus;
}

MenuOpen::~MenuOpen() {
  --open_menus;
}

bool MenuOpen::Answering() {
  if (open_menus > 0) return true;
  return std::any_of(wxTopLevelWindows.begin(), wxTopLevelWindows.end(),
                     [](wxWindow* window) {
                       const auto* dialog = dynamic_cast<wxDialog*>(window);
                       return dialog != nullptr && dialog->IsModal();
                     });
}

}  // namespace mandua::gui
