#include "desktop/menus.h"

#include <wx/defs.h>

#ifdef __WXGTK__
#include <gdk/gdkx.h>
#include <gtk/gtk.h>

#include <cstring>
#endif

namespace mandua::gui {

#ifdef __WXGTK__
namespace {

// GTK tells widgets of a new style only once their window is shown, which for a
// menu is after it was measured.
void Restyle(GtkWidget* widget, gpointer) {
  // Asking for anything of the style brings it up to date.
  GdkRGBA colour;
  auto* style = gtk_widget_get_style_context(widget);
  gtk_style_context_get_color(style, gtk_style_context_get_state(style),
                              &colour);
  g_signal_emit_by_name(widget, "style-updated");
  if (GTK_IS_CONTAINER(widget)) {
    gtk_container_forall(GTK_CONTAINER(widget), Restyle, nullptr);
  }
}

// Called when a menu is visible and does not have a place yet.
void Fit(GtkWidget* menu, gpointer) {
  auto* popup = gtk_widget_get_toplevel(menu);
  auto* window = gtk_widget_get_window(popup);
  // Without one it was never open, and has no size to remember.
  if (window == nullptr || !GTK_IS_WINDOW(popup)) return;
  Restyle(popup, nullptr);
  GtkRequisition size;
  gtk_widget_get_preferred_size(popup, nullptr, &size);
  gdk_window_resize(window, size.width, size.height);
}

gboolean Press(GtkWidget* bar, GdkEventButton* event, gpointer) {
  if (event->type != GDK_BUTTON_PRESS) return FALSE;
  // Clicks on the open menu come through here too.
  auto* pressed = gtk_get_event_widget(reinterpret_cast<GdkEvent*>(event));
  auto* item = pressed == nullptr
                   ? nullptr
                   : gtk_widget_get_ancestor(pressed, GTK_TYPE_MENU_ITEM);
  if (item == nullptr || gtk_widget_get_parent(item) != bar) return FALSE;
  auto* menu = gtk_menu_item_get_submenu(GTK_MENU_ITEM(item));
  if (menu == nullptr || !gtk_widget_get_visible(menu)) return FALSE;
  gtk_menu_shell_cancel(GTK_MENU_SHELL(bar));
  return TRUE;
}

// Whether the window with the keyboard is one of this app.
bool Active(GdkWindow* root) {
  int length = 0;
  guchar* data = nullptr;
  if (!gdk_property_get(root, gdk_atom_intern("_NET_ACTIVE_WINDOW", FALSE),
                        gdk_atom_intern("WINDOW", FALSE), 0, sizeof(gulong),
                        FALSE, nullptr, nullptr, &length, &data)) {
    return true;
  }
  gulong window = 0;
  if (length >= static_cast<int>(sizeof(window))) {
    std::memcpy(&window, data, sizeof(window));
  }
  g_free(data);
  return gdk_x11_window_lookup_for_display(gdk_window_get_display(root),
                                           window) != nullptr;
}

// GTK hears nothing of the keyboard while a menu is open, but the desktop tells
// everybody who has it.
GdkFilterReturn Leave(GdkXEvent* native, GdkEvent*, gpointer data) {
  const auto& event = *static_cast<XEvent*>(native);
  if (event.type != PropertyNotify ||
      event.xproperty.atom != gdk_x11_get_xatom_by_name("_NET_ACTIVE_WINDOW")) {
    return GDK_FILTER_CONTINUE;
  }
  auto* open = gtk_grab_get_current();
  if (GTK_IS_MENU_SHELL(open) && !Active(static_cast<GdkWindow*>(data))) {
    gtk_menu_shell_cancel(GTK_MENU_SHELL(open));
  }
  return GDK_FILTER_CONTINUE;
}

}  // namespace
#endif

void ImproveMenus() {
#ifdef __WXGTK__
  const auto watch = [](GSignalInvocationHint*, guint, const GValue* values,
                        gpointer) -> gboolean {
    auto* widget = GTK_WIDGET(g_value_get_object(values));
    if (GTK_IS_MENU(widget)) {
      // Once for each, however often this happens.
      g_signal_handlers_disconnect_by_func(
          widget, reinterpret_cast<gpointer>(Fit), nullptr);
      g_signal_connect(widget, "show", G_CALLBACK(Fit), nullptr);
    } else if (GTK_IS_MENU_BAR(widget)) {
      g_signal_handlers_disconnect_by_func(
          widget, reinterpret_cast<gpointer>(Press), nullptr);
      g_signal_connect(widget, "button-press-event", G_CALLBACK(Press),
                       nullptr);
    }
    return TRUE;
  };
  g_signal_add_emission_hook(g_signal_lookup("realize", GTK_TYPE_WIDGET), 0,
                             watch, nullptr, nullptr);
  auto* root = gdk_get_default_root_window();
  if (!GDK_IS_X11_WINDOW(root)) return;
  gdk_window_set_events(root,
                        static_cast<GdkEventMask>(gdk_window_get_events(root) |
                                                  GDK_PROPERTY_CHANGE_MASK));
  gdk_window_add_filter(root, Leave, root);
#endif
}

}  // namespace mandua::gui
