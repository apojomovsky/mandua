// Stands in for the notifications of a desktop, and for its place for icons, of
// which it writes who puts one there. It writes what it is asked to
// show, and what is read from its input, such as `3 done`, is what the user
// touches. With a number, it also tells whether the desktop is dark, 1, or
// light, 2, which `2 scheme` changes.
#include <gio/gio.h>
#include <glib-unix.h>
#include <unistd.h>

#include <iostream>
#include <sstream>
#include <string>

namespace {

constexpr char kName[] = "org.freedesktop.Notifications";
constexpr char kPath[] = "/org/freedesktop/Notifications";
constexpr char kFace[] =
    "<node><interface name='org.freedesktop.Notifications'>"
    "<method name='GetCapabilities'><arg type='as' direction='out'/></method>"
    "<method name='Notify'>"
    "<arg type='s' direction='in'/><arg type='u' direction='in'/>"
    "<arg type='s' direction='in'/><arg type='s' direction='in'/>"
    "<arg type='s' direction='in'/><arg type='as' direction='in'/>"
    "<arg type='a{sv}' direction='in'/><arg type='i' direction='in'/>"
    "<arg type='u' direction='out'/></method>"
    "<method name='CloseNotification'><arg type='u' direction='in'/></method>"
    "</interface></node>";

constexpr char kIcons[] = "org.kde.StatusNotifierWatcher";
constexpr char kIconsPath[] = "/StatusNotifierWatcher";
constexpr char kIconsFace[] =
    "<node><interface name='org.kde.StatusNotifierWatcher'>"
    "<method name='RegisterStatusNotifierItem'>"
    "<arg type='s' direction='in'/></method></interface></node>";

constexpr char kPortal[] = "org.freedesktop.portal.Desktop";
constexpr char kPortalPath[] = "/org/freedesktop/portal/desktop";
constexpr char kPortalFace[] =
    "<node><interface name='org.freedesktop.portal.Settings'>"
    "<method name='Read'><arg type='s' direction='in'/>"
    "<arg type='s' direction='in'/><arg type='v' direction='out'/></method>"
    "</interface></node>";

guint32 last = 0;
// What it says of dark, 1, or light, 2.
guint32 scheme = 0;

void TakeIcon(GDBusConnection*, const gchar*, const gchar*, const gchar*,
              const gchar*, GVariant* values, GDBusMethodInvocation* call,
              gpointer) {
  const gchar* who = nullptr;
  g_variant_get(values, "(&s)", &who);
  std::cout << "icon " << who << std::endl;
  g_dbus_method_invocation_return_value(call, nullptr);
}

void Answer(GDBusConnection*, const gchar*, const gchar*, const gchar*,
            const gchar* method, GVariant* values, GDBusMethodInvocation* call,
            gpointer) {
  if (g_str_equal(method, "GetCapabilities")) {
    const gchar* all[] = {"actions", "body", "body-markup", nullptr};
    g_dbus_method_invocation_return_value(call, g_variant_new("(^as)", all));
  } else if (g_str_equal(method, "Notify")) {
    const gchar* title = nullptr;
    const gchar* body = nullptr;
    GVariant* actions = nullptr;
    g_variant_get(values, "(&su&s&s&s@as@a{sv}i)", nullptr, nullptr, nullptr,
                  &title, &body, &actions, nullptr, nullptr);
    std::cout << "show " << ++last << " " << title << " | " << body << " |";
    GVariantIter each;
    g_variant_iter_init(&each, actions);
    const gchar* word = nullptr;
    while (g_variant_iter_next(&each, "&s", &word) != 0) {
      std::cout << " " << word;
    }
    std::cout << std::endl;
    g_variant_unref(actions);
    g_dbus_method_invocation_return_value(call, g_variant_new("(u)", last));
  } else {
    guint32 number = 0;
    g_variant_get(values, "(u)", &number);
    std::cout << "close " << number << std::endl;
    g_dbus_method_invocation_return_value(call, nullptr);
  }
}

}  // namespace

int main(int count, char* words[]) {
  GDBusConnection* bus = g_bus_get_sync(G_BUS_TYPE_SESSION, nullptr, nullptr);
  if (bus == nullptr) return 1;
  static const GDBusInterfaceVTable table = {Answer, nullptr, nullptr, {}};
  GDBusNodeInfo* face = g_dbus_node_info_new_for_xml(kFace, nullptr);
  g_dbus_connection_register_object(bus, kPath, face->interfaces[0], &table,
                                    nullptr, nullptr, nullptr);
  g_bus_own_name_on_connection(bus, kName, G_BUS_NAME_OWNER_FLAGS_NONE, nullptr,
                               nullptr, nullptr, nullptr);
  static const GDBusInterfaceVTable icons = {TakeIcon, nullptr, nullptr, {}};
  face = g_dbus_node_info_new_for_xml(kIconsFace, nullptr);
  g_dbus_connection_register_object(bus, kIconsPath, face->interfaces[0],
                                    &icons, nullptr, nullptr, nullptr);
  g_bus_own_name_on_connection(bus, kIcons, G_BUS_NAME_OWNER_FLAGS_NONE,
                               nullptr, nullptr, nullptr, nullptr);
  if (count > 1) {
    scheme = static_cast<guint32>(std::stoul(words[1]));
    static const GDBusInterfaceVTable look = {
        [](GDBusConnection*, const gchar*, const gchar*, const gchar*,
           const gchar*, GVariant*, GDBusMethodInvocation* call, gpointer) {
          g_dbus_method_invocation_return_value(
              call, g_variant_new("(v)", g_variant_new_variant(
                                             g_variant_new_uint32(scheme))));
        },
        nullptr,
        nullptr,
        {}};
    face = g_dbus_node_info_new_for_xml(kPortalFace, nullptr);
    g_dbus_connection_register_object(bus, kPortalPath, face->interfaces[0],
                                      &look, nullptr, nullptr, nullptr);
    g_bus_own_name_on_connection(bus, kPortal, G_BUS_NAME_OWNER_FLAGS_NONE,
                                 nullptr, nullptr, nullptr, nullptr);
  }
  g_unix_fd_add(
      STDIN_FILENO, G_IO_IN,
      [](gint, GIOCondition, gpointer data) -> gboolean {
        std::string line;
        if (!std::getline(std::cin, line)) return G_SOURCE_REMOVE;
        std::istringstream words(line);
        guint32 number = 0;
        std::string action;
        words >> number >> action;
        if (action == "scheme") {
          scheme = number;
          g_dbus_connection_emit_signal(
              static_cast<GDBusConnection*>(data), nullptr, kPortalPath,
              "org.freedesktop.portal.Settings", "SettingChanged",
              g_variant_new("(ssv)", "org.freedesktop.appearance",
                            "color-scheme", g_variant_new_uint32(scheme)),
              nullptr);
          return G_SOURCE_CONTINUE;
        }
        g_dbus_connection_emit_signal(
            static_cast<GDBusConnection*>(data), nullptr, kPath, kName,
            "ActionInvoked", g_variant_new("(us)", number, action.c_str()),
            nullptr);
        return G_SOURCE_CONTINUE;
      },
      bus);
  g_main_loop_run(g_main_loop_new(nullptr, FALSE));
}
