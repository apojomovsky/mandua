#include "desktop/system_look.h"

#include <string>
#include <utility>

#ifdef __WXMSW__
#include <windows.h>
#endif
#ifdef __WXGTK__
#include <gio/gio.h>
#include <gtk/gtk.h>
#endif

namespace mandua::gui {

#ifdef __WXGTK__
namespace {

// Where the desktops of Linux tell what somebody prefers.
constexpr char kPortal[] = "org.freedesktop.portal.Desktop";
constexpr char kPath[] = "/org/freedesktop/portal/desktop";
constexpr char kFace[] = "org.freedesktop.portal.Settings";
constexpr char kGroup[] = "org.freedesktop.appearance";
constexpr char kKey[] = "color-scheme";
// Nobody waits longer than this for the first window.
constexpr int kMostMilliseconds = 300;

// 0 is no preference, 1 dark and 2 light.
bool IsLight(GVariant* value) {
  value = g_variant_ref(value);
  while (g_variant_is_of_type(value, G_VARIANT_TYPE_VARIANT)) {
    GVariant* inside = g_variant_get_variant(value);
    g_variant_unref(value);
    value = inside;
  }
  const guint32 scheme = g_variant_is_of_type(value, G_VARIANT_TYPE_UINT32)
                             ? g_variant_get_uint32(value)
                             : 1;
  g_variant_unref(value);
  if (scheme != 0) return scheme == 2;
  // GNOME says this when it is light. Others may only have a dark theme.
  static const bool dark_theme = [] {
    gchar* name = nullptr;
    g_object_get(gtk_settings_get_default(), "gtk-theme-name", &name, nullptr);
    const std::string theme = name == nullptr ? "" : name;
    g_free(name);
    return theme.ends_with("dark") || theme.ends_with("Dark");
  }();
  return !dark_theme;
}

}  // namespace

bool SystemIsLight() {
  GDBusConnection* bus = g_bus_get_sync(G_BUS_TYPE_SESSION, nullptr, nullptr);
  if (bus == nullptr) return false;
  GVariant* answer = g_dbus_connection_call_sync(
      bus, kPortal, kPath, kFace, "Read", g_variant_new("(ss)", kGroup, kKey),
      G_VARIANT_TYPE("(v)"), G_DBUS_CALL_FLAGS_NONE, kMostMilliseconds, nullptr,
      nullptr);
  g_object_unref(bus);
  if (answer == nullptr) return false;
  GVariant* value = g_variant_get_child_value(answer, 0);
  const bool light = IsLight(value);
  g_variant_unref(value);
  g_variant_unref(answer);
  return light;
}

void OnSystemLook(std::function<void()> changed) {
  static std::function<void()> tell;
  tell = std::move(changed);
  static const bool listening = [] {
    // Kept open, as the app may have no other use for it.
    GDBusConnection* bus = g_bus_get_sync(G_BUS_TYPE_SESSION, nullptr, nullptr);
    if (bus == nullptr) return false;
    g_dbus_connection_signal_subscribe(
        bus, kPortal, kFace, "SettingChanged", kPath, kGroup,
        G_DBUS_SIGNAL_FLAGS_NONE,
        [](GDBusConnection*, const gchar*, const gchar*, const gchar*,
           const gchar*, GVariant*, gpointer) {
          tell();
        },
        nullptr, nullptr);
    return true;
  }();
  static_cast<void>(listening);
}
#elif defined(__WXMSW__)
bool SystemIsLight() {
  DWORD light = 0;
  DWORD size = sizeof(light);
  return RegGetValueW(HKEY_CURRENT_USER,
                      L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\P"
                      L"ersonalize",
                      L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &light,
                      &size) == ERROR_SUCCESS &&
         light != 0;
}

void OnSystemLook(std::function<void()> /*changed*/) {}
#else
bool SystemIsLight() {
  return false;
}

void OnSystemLook(std::function<void()> /*changed*/) {}
#endif

}  // namespace mandua::gui
