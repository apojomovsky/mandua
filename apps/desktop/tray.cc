#include "desktop/tray.h"

#include <fcntl.h>
#include <gio/gio.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#include <wx/app.h>
#include <wx/image.h>

#include <array>
#include <cerrno>
#include <functional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "mandua/language.h"
#include "mandua/places.h"

#include "desktop/logo.h"
#include "remind/notifier.h"

// Last, as it calls macros what others use as names.
#include <gdk/gdkx.h>

namespace mandua::gui {
namespace {

constexpr char kWatcher[] = "org.kde.StatusNotifierWatcher";
constexpr char kWatcherPath[] = "/StatusNotifierWatcher";
constexpr char kItemPath[] = "/StatusNotifierItem";
constexpr char kMenuPath[] = "/MenuBar";
constexpr char kItem[] = "org.kde.StatusNotifierItem";
constexpr char kMenu[] = "com.canonical.dbusmenu";
constexpr char kItemFace[] =
    "<node><interface name='org.kde.StatusNotifierItem'>"
    "<property name='Category' type='s' access='read'/>"
    "<property name='Id' type='s' access='read'/>"
    "<property name='Title' type='s' access='read'/>"
    "<property name='Status' type='s' access='read'/>"
    "<property name='WindowId' type='i' access='read'/>"
    "<property name='IconName' type='s' access='read'/>"
    "<property name='IconPixmap' type='a(iiay)' access='read'/>"
    "<property name='ToolTip' type='(sa(iiay)ss)' access='read'/>"
    "<property name='ItemIsMenu' type='b' access='read'/>"
    "<property name='Menu' type='o' access='read'/>"
    "<method name='Activate'><arg type='i' direction='in'/>"
    "<arg type='i' direction='in'/></method>"
    "<method name='SecondaryActivate'><arg type='i' direction='in'/>"
    "<arg type='i' direction='in'/></method>"
    "<method name='ContextMenu'><arg type='i' direction='in'/>"
    "<arg type='i' direction='in'/></method>"
    "<method name='Scroll'><arg type='i' direction='in'/>"
    "<arg type='s' direction='in'/></method>"
    "<signal name='NewToolTip'/></interface></node>";
constexpr char kMenuFace[] =
    "<node><interface name='com.canonical.dbusmenu'>"
    "<property name='Version' type='u' access='read'/>"
    "<property name='TextDirection' type='s' access='read'/>"
    "<property name='Status' type='s' access='read'/>"
    "<property name='IconThemePath' type='as' access='read'/>"
    "<method name='GetLayout'><arg type='i' direction='in'/>"
    "<arg type='i' direction='in'/><arg type='as' direction='in'/>"
    "<arg type='u' direction='out'/><arg type='(ia{sv}av)' direction='out'/>"
    "</method>"
    "<method name='GetGroupProperties'><arg type='ai' direction='in'/>"
    "<arg type='as' direction='in'/><arg type='a(ia{sv})' direction='out'/>"
    "</method>"
    "<method name='GetProperty'><arg type='i' direction='in'/>"
    "<arg type='s' direction='in'/><arg type='v' direction='out'/></method>"
    "<method name='Event'><arg type='i' direction='in'/>"
    "<arg type='s' direction='in'/><arg type='v' direction='in'/>"
    "<arg type='u' direction='in'/></method>"
    "<method name='EventGroup'><arg type='a(isvu)' direction='in'/>"
    "<arg type='ai' direction='out'/></method>"
    "<method name='AboutToShow'><arg type='i' direction='in'/>"
    "<arg type='b' direction='out'/></method>"
    "<method name='AboutToShowGroup'><arg type='ai' direction='in'/>"
    "<arg type='ai' direction='out'/><arg type='ai' direction='out'/></method>"
    "<signal name='LayoutUpdated'><arg type='u'/><arg type='i'/></signal>"
    "</interface></node>";

// The rows of the menu, by their numbers in the protocol. Zero is the menu.
enum Row : gint32 { kRoot, kOpen, kState, kLine, kQuit, kRows };

// The picture of the app in some sizes, as the protocol wants it: each pixel in
// four bytes, transparency first.
GVariant* Pictures() {
  GVariantBuilder all;
  g_variant_builder_init(&all, G_VARIANT_TYPE("a(iiay)"));
  const wxIconBundle icons = LogoIcons();
  for (const int size : {24, 48}) {
    wxBitmap bitmap;
    bitmap.CopyFromIcon(icons.GetIcon(wxSize(size, size)));
    const wxImage image = bitmap.ConvertToImage();
    std::vector<guchar> pixels;
    pixels.reserve(static_cast<std::size_t>(size) * size * 4);
    for (int y = 0; y < size; ++y) {
      for (int x = 0; x < size; ++x) {
        pixels.push_back(image.HasAlpha() ? image.GetAlpha(x, y) : 255);
        pixels.push_back(image.GetRed(x, y));
        pixels.push_back(image.GetGreen(x, y));
        pixels.push_back(image.GetBlue(x, y));
      }
    }
    g_variant_builder_add(
        &all, "(ii@ay)", size, size,
        g_variant_new_fixed_array(G_VARIANT_TYPE_BYTE, pixels.data(),
                                  pixels.size(), 1));
  }
  return g_variant_builder_end(&all);
}

}  // namespace

class Tray::Impl {
 public:
  Impl(Handlers handlers, std::string state)
      : handlers_(std::move(handlers)), state_(std::move(state)) {
    bus_ = g_bus_get_sync(G_BUS_TYPE_SESSION, nullptr, nullptr);
    if (bus_ == nullptr) return;
    static const GDBusInterfaceVTable item = {
        [](GDBusConnection*, const gchar*, const gchar*, const gchar*,
           const gchar* method, GVariant*, GDBusMethodInvocation* call,
           gpointer self) {
          g_dbus_method_invocation_return_value(call, nullptr);
          if (std::string_view(method) != "Scroll") {
            static_cast<Impl*>(self)->Choose(kOpen);
          }
        },
        [](GDBusConnection*, const gchar*, const gchar*, const gchar*,
           const gchar* name, GError**, gpointer self) {
          return static_cast<Impl*>(self)->OfItem(name);
        },
        nullptr,
        {}};
    static const GDBusInterfaceVTable menu = {
        [](GDBusConnection*, const gchar*, const gchar*, const gchar*,
           const gchar* method, GVariant* values, GDBusMethodInvocation* call,
           gpointer self) {
          static_cast<Impl*>(self)->Answer(method, values, call);
        },
        [](GDBusConnection*, const gchar*, const gchar*, const gchar*,
           const gchar* name, GError**, gpointer) {
          return OfMenu(name);
        },
        nullptr,
        {}};
    objects_ = {Register(kItemPath, kItemFace, &item),
                Register(kMenuPath, kMenuFace, &menu)};
    // Also if what shows the icons starts later, or again.
    watching_ = g_bus_watch_name_on_connection(
        bus_, kWatcher, G_BUS_NAME_WATCHER_FLAGS_NONE,
        [](GDBusConnection* bus, const gchar*, const gchar*, gpointer) {
          g_dbus_connection_call(
              bus, kWatcher, kWatcherPath, kWatcher,
              "RegisterStatusNotifierItem",
              g_variant_new("(s)", g_dbus_connection_get_unique_name(bus)),
              nullptr, G_DBUS_CALL_FLAGS_NONE, -1, nullptr, nullptr, nullptr);
        },
        nullptr, this, nullptr);
  }

  ~Impl() {
    if (bus_ == nullptr) return;
    g_bus_unwatch_name(watching_);
    for (const guint object : objects_) {
      if (object != 0) g_dbus_connection_unregister_object(bus_, object);
    }
    g_object_unref(bus_);
  }

  Impl(const Impl&) = delete;
  Impl& operator=(const Impl&) = delete;

  void Tell(const std::string& state) {
    if (bus_ == nullptr || state == state_) return;
    state_ = state;
    g_dbus_connection_emit_signal(bus_, nullptr, kItemPath, kItem, "NewToolTip",
                                  nullptr, nullptr);
    g_dbus_connection_emit_signal(
        bus_, nullptr, kMenuPath, kMenu, "LayoutUpdated",
        g_variant_new("(ui)", ++revision_, kRoot), nullptr);
  }

 private:
  guint Register(const char* path, const char* text,
                 const GDBusInterfaceVTable* table) {
    GDBusNodeInfo* face = g_dbus_node_info_new_for_xml(text, nullptr);
    const guint object = g_dbus_connection_register_object(
        bus_, path, face->interfaces[0], table, this, nullptr, nullptr);
    g_dbus_node_info_unref(face);
    return object;
  }

  // Later, as it may destroy this, which is answering a message.
  void Choose(gint32 row) {
    if (row == kOpen) wxTheApp->CallAfter(handlers_.open);
    if (row == kQuit) wxTheApp->CallAfter(handlers_.quit);
  }

  GVariant* OfItem(std::string_view name) const {
    if (name == "Category") return g_variant_new_string("ApplicationStatus");
    if (name == "Id") return g_variant_new_string("mandua");
    if (name == "Title") return g_variant_new_string("Mandu'a");
    if (name == "Status") return g_variant_new_string("Active");
    if (name == "WindowId") return g_variant_new_int32(0);
    if (name == "IconPixmap") return Pictures();
    if (name == "ItemIsMenu") return g_variant_new_boolean(FALSE);
    if (name == "Menu") return g_variant_new_object_path(kMenuPath);
    if (name == "ToolTip") {
      return g_variant_new(
          "(s@a(iiay)ss)", "",
          g_variant_new_array(G_VARIANT_TYPE("(iiay)"), nullptr, 0), "Mandu'a",
          state_.c_str());
    }
    return g_variant_new_string("");
  }

  static GVariant* OfMenu(std::string_view name) {
    if (name == "Version") return g_variant_new_uint32(3);
    if (name == "TextDirection") return g_variant_new_string("ltr");
    if (name == "Status") return g_variant_new_string("normal");
    return g_variant_new_strv(nullptr, 0);
  }

  // What a row is like, as "a{sv}".
  GVariant* Look(gint32 row) const {
    GVariantBuilder look;
    g_variant_builder_init(&look, G_VARIANT_TYPE_VARDICT);
    const auto text = [&](const char* name, const std::string& value) {
      g_variant_builder_add(&look, "{sv}", name,
                            g_variant_new_string(value.c_str()));
    };
    if (row == kRoot) text("children-display", "submenu");
    if (row == kOpen) text("label", Tr("Open Mandu'a"));
    if (row == kLine) text("type", "separator");
    if (row == kQuit) text("label", Tr("Quit"));
    if (row == kState) {
      // An underscore would mark the key of a row.
      std::string shown;
      for (const char c : state_) shown += c == '_' ? "__" : std::string(1, c);
      text("label", shown);
      g_variant_builder_add(&look, "{sv}", "enabled",
                            g_variant_new_boolean(FALSE));
    }
    return g_variant_builder_end(&look);
  }

  GVariant* Layout(gint32 row, bool deep) const {
    GVariantBuilder rows;
    g_variant_builder_init(&rows, G_VARIANT_TYPE("av"));
    if (row == kRoot && deep) {
      for (gint32 each = kRoot + 1; each < kRows; ++each) {
        g_variant_builder_add(&rows, "v", Layout(each, false));
      }
    }
    return g_variant_new("(i@a{sv}@av)", row, Look(row),
                         g_variant_builder_end(&rows));
  }

  void Answer(std::string_view method, GVariant* values,
              GDBusMethodInvocation* call) {
    GVariant* answer = nullptr;
    if (method == "GetLayout") {
      gint32 row = 0;
      gint32 depth = 0;
      g_variant_get(values, "(iias)", &row, &depth, nullptr);
      answer =
          g_variant_new("(u@(ia{sv}av))", revision_, Layout(row, depth != 0));
    } else if (method == "GetGroupProperties") {
      GVariantIter* wanted = nullptr;
      g_variant_get(values, "(aias)", &wanted, nullptr);
      GVariantBuilder all;
      g_variant_builder_init(&all, G_VARIANT_TYPE("a(ia{sv})"));
      const auto add = [&](gint32 row) {
        g_variant_builder_add(&all, "(i@a{sv})", row, Look(row));
      };
      // None means all of them.
      if (g_variant_iter_n_children(wanted) == 0) {
        for (gint32 row = kRoot; row < kRows; ++row) add(row);
      }
      gint32 row = 0;
      while (g_variant_iter_next(wanted, "i", &row) != 0) {
        if (row >= kRoot && row < kRows) add(row);
      }
      g_variant_iter_free(wanted);
      answer = g_variant_new("(@a(ia{sv}))", g_variant_builder_end(&all));
    } else if (method == "GetProperty") {
      gint32 row = 0;
      const gchar* name = nullptr;
      g_variant_get(values, "(i&s)", &row, &name);
      GVariant* look = g_variant_ref_sink(Look(row));
      GVariant* value = g_variant_lookup_value(look, name, nullptr);
      answer = g_variant_new(
          "(v)", value != nullptr ? value : g_variant_new_string(""));
      if (value != nullptr) g_variant_unref(value);
      g_variant_unref(look);
    } else if (method == "Event") {
      gint32 row = 0;
      const gchar* what = nullptr;
      g_variant_get(values, "(i&svu)", &row, &what, nullptr, nullptr);
      if (std::string_view(what) == "clicked") Choose(row);
    } else if (method == "EventGroup") {
      GVariantIter* events = nullptr;
      g_variant_get(values, "(a(isvu))", &events);
      gint32 row = 0;
      const gchar* what = nullptr;
      while (g_variant_iter_next(events, "(i&svu)", &row, &what, nullptr,
                                 nullptr) != 0) {
        if (std::string_view(what) == "clicked") Choose(row);
      }
      g_variant_iter_free(events);
      answer = g_variant_new("(ai)", nullptr);
    } else if (method == "AboutToShow") {
      answer = g_variant_new("(b)", FALSE);
    } else if (method == "AboutToShowGroup") {
      answer = g_variant_new("(aiai)", nullptr, nullptr);
    }
    g_dbus_method_invocation_return_value(call, answer);
  }

  const Handlers handlers_;
  std::string state_;
  GDBusConnection* bus_ = nullptr;
  std::array<guint, 2> objects_ = {};
  guint watching_ = 0;
  guint32 revision_ = 1;
};

Tray::Tray(Handlers handlers, const std::string& state)
    : impl_(std::make_unique<Impl>(std::move(handlers), state)) {}

Tray::~Tray() = default;

void Tray::Tell(const std::string& state) {
  impl_->Tell(state);
}

std::unique_ptr<Claim> Claim::Take(const std::filesystem::path& root) {
  std::error_code ignored;
  const auto whole = std::filesystem::weakly_canonical(root, ignored).string();
  const auto& folder = CurrentPlaces().state;
  std::filesystem::create_directories(folder, ignored);
  const auto file =
      folder / ("open-" + std::to_string(std::hash<std::string>{}(whole)));
  // Not for the programs that this one starts, which may outlive it.
  const int held =
      open(file.c_str(), O_RDWR | O_CREAT | O_CLOEXEC, S_IRUSR | S_IWUSR);
  if (held >= 0 && flock(held, LOCK_EX | LOCK_NB) != 0 &&
      errno == EWOULDBLOCK) {
    close(held);
    return nullptr;
  }
  // Where nothing can be written, it is better to have two than none.
  return std::unique_ptr<Claim>(new Claim(held));
}

Claim::~Claim() {
  if (held_ >= 0) close(static_cast<int>(held_));
}

bool ShowsTray() {
  GDBusConnection* bus = g_bus_get_sync(G_BUS_TYPE_SESSION, nullptr, nullptr);
  if (bus == nullptr) return false;
  GVariant* answer = g_dbus_connection_call_sync(
      bus, "org.freedesktop.DBus", "/org/freedesktop/DBus",
      "org.freedesktop.DBus", "NameHasOwner",
      g_variant_new("(s)", "org.kde.StatusNotifierWatcher"),
      G_VARIANT_TYPE("(b)"), G_DBUS_CALL_FLAGS_NONE, 500, nullptr, nullptr);
  g_object_unref(bus);
  if (answer == nullptr) return false;
  gboolean there = FALSE;
  g_variant_get(answer, "(b)", &there);
  g_variant_unref(answer);
  return there != FALSE;
}

bool ShowOpenApp(const std::filesystem::path& root, const std::string& tag) {
  auto* display = gdk_display_get_default();
  const char* token = GDK_IS_X11_DISPLAY(display)
                          ? gdk_x11_display_get_startup_notification_id(display)
                          : nullptr;
  if (!remind::OpenInApp(root, tag, token != nullptr ? token : "")) {
    return false;
  }
  // The desktop may be showing that something is about to open.
  gdk_notify_startup_complete();
  return true;
}

}  // namespace mandua::gui
