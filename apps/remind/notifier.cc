#include "remind/notifier.h"

#include <gio/gio.h>
#include <glib-unix.h>
#include <sys/timerfd.h>
#include <unistd.h>

#include <chrono>
#include <cstdint>
#include <ctime>
#include <exception>
#include <iostream>
#include <map>
#include <optional>
#include <set>
#include <system_error>
#include <utility>

#include "mandua/language.h"
#include "mandua/reminders.h"
#include "mandua/settings.h"

namespace mandua::remind {
namespace {

namespace fs = std::filesystem;

constexpr char kDesktop[] = "org.freedesktop.Notifications";
constexpr char kDesktopPath[] = "/org/freedesktop/Notifications";
constexpr char kId[] = "io.github.apojomovsky.mandua";
constexpr char kDoor[] = "/io/github/apojomovsky/mandua";
constexpr char kDoorFace[] =
    "<node><interface name='io.github.apojomovsky.mandua.App'>"
    "<method name='Open'><arg type='s' direction='in'/>"
    "<arg type='s' direction='in'/></method></interface></node>";
// Many files may change together. In an app, looking at thousands of notes
// would be felt while typing, so it waits for a longer pause.
constexpr guint kPause = 400;
constexpr const char* kOwnFolder = ".mandua";
constexpr guint kAppPause = 3000;
constexpr std::chrono::minutes kRetry{5};

// A name for each folder of notes, as each has its own reminders.
std::string BusName(const char* what, const fs::path& root) {
  std::error_code ignored;
  std::uint64_t hash = 14695981039346656037U;
  for (const char c : fs::weakly_canonical(root, ignored).string()) {
    hash = (hash ^ static_cast<unsigned char>(c)) * 1099511628211U;
  }
  char text[20];
  g_snprintf(text, sizeof text, "%016" G_GINT64_MODIFIER "x",
             static_cast<guint64>(hash));
  return std::string(kId) + '.' + what + ".n" + text;
}

std::string Escaped(const std::string& text) {
  gchar* escaped = g_markup_escape_text(text.c_str(), -1);
  std::string result = escaped;
  g_free(escaped);
  return result;
}

}  // namespace

class Notifier::Impl {
 public:
  Impl(Workspace& workspace, Role role, Handlers handlers)
      : workspace_(workspace),
        reminders_(workspace),
        role_(role),
        handlers_(std::move(handlers)) {
    timer_ = timerfd_create(CLOCK_REALTIME, TFD_NONBLOCK | TFD_CLOEXEC);
    if (timer_ >= 0) {
      ticking_ = g_unix_fd_add(
          timer_, G_IO_IN,
          [](gint fd, GIOCondition, gpointer self) -> gboolean {
            std::uint64_t times = 0;
            // It fails when the clock is set, which is a reason to look too.
            static_cast<void>(!read(fd, &times, sizeof times));
            static_cast<Impl*>(self)->Look();
            return G_SOURCE_CONTINUE;
          },
          this);
    }
    const bool background = role == Role::kBackground;
    owning_ = g_bus_own_name(
        G_BUS_TYPE_SESSION, BusName("Reminders", workspace.Root()).c_str(),
        static_cast<GBusNameOwnerFlags>(
            G_BUS_NAME_OWNER_FLAGS_ALLOW_REPLACEMENT |
            (background ? G_BUS_NAME_OWNER_FLAGS_REPLACE : 0)),
        [](GDBusConnection* bus, const gchar*, gpointer self) {
          static_cast<Impl*>(self)->Connect(bus);
        },
        [](GDBusConnection*, const gchar*, gpointer self) {
          static_cast<Impl*>(self)->Begin();
        },
        [](GDBusConnection*, const gchar*, gpointer self) {
          static_cast<Impl*>(self)->End();
        },
        this, nullptr);
  }

  ~Impl() {
    End();
    if (pause_ != 0) g_source_remove(pause_);
    if (ticking_ != 0) g_source_remove(ticking_);
    if (timer_ >= 0) close(timer_);
    if (owning_ != 0) g_bus_unown_name(owning_);
    if (door_ != 0) g_bus_unown_name(door_);
    if (bus_ == nullptr) return;
    if (heard_ != 0) g_dbus_connection_signal_unsubscribe(bus_, heard_);
    if (object_ != 0) g_dbus_connection_unregister_object(bus_, object_);
    g_object_unref(bus_);
  }

  Impl(const Impl&) = delete;
  Impl& operator=(const Impl&) = delete;

  void Soon() {
    if (!first_) return;
    if (pause_ != 0) g_source_remove(pause_);
    pause_ = g_timeout_add(
        role_ == Role::kApp ? kAppPause : kPause,
        [](gpointer self) -> gboolean {
          static_cast<Impl*>(self)->pause_ = 0;
          static_cast<Impl*>(self)->Look();
          return G_SOURCE_REMOVE;
        },
        this);
  }

 private:
  void Connect(GDBusConnection* bus) {
    bus_ = G_DBUS_CONNECTION(g_object_ref(bus));
    heard_ = g_dbus_connection_signal_subscribe(
        bus, kDesktop, kDesktop, nullptr, kDesktopPath, nullptr,
        G_DBUS_SIGNAL_FLAGS_NONE,
        [](GDBusConnection*, const gchar*, const gchar*, const gchar*,
           const gchar* signal, GVariant* values, gpointer self) {
          static_cast<Impl*>(self)->Hear(signal, values);
        },
        this, nullptr);
    if (role_ != Role::kApp) return;
    static const GDBusInterfaceVTable table = {
        [](GDBusConnection*, const gchar*, const gchar*, const gchar*,
           const gchar*, GVariant* values, GDBusMethodInvocation* call,
           gpointer self) {
          const gchar* tag = nullptr;
          const gchar* token = nullptr;
          g_variant_get(values, "(&s&s)", &tag, &token);
          const std::string of = tag;
          const std::string with = token;
          g_dbus_method_invocation_return_value(call, nullptr);
          static_cast<Impl*>(self)->handlers_.open(of, with);
        },
        nullptr,
        nullptr,
        {}};
    GDBusNodeInfo* face = g_dbus_node_info_new_for_xml(kDoorFace, nullptr);
    object_ = g_dbus_connection_register_object(bus, kDoor, face->interfaces[0],
                                                &table, this, nullptr, nullptr);
    g_dbus_node_info_unref(face);
    door_ = g_bus_own_name_on_connection(
        bus, BusName("App", workspace_.Root()).c_str(),
        G_BUS_NAME_OWNER_FLAGS_NONE, nullptr, nullptr, nullptr, nullptr);
  }

  // Nobody else tells about these notes.
  void Begin() {
    first_ = true;
    Look();
  }

  // Another one does, or there is no bus.
  void End() {
    const bool was = std::exchange(first_, false);
    for (auto& [folder, monitor] : watched_) Forget(monitor);
    watched_.clear();
    if (handlers_.replaced && (was || bus_ == nullptr)) handlers_.replaced();
  }

  void Look() {
    if (!first_) return;
    // The device may be in another zone by now.
    tzset();
    const auto now = std::chrono::floor<std::chrono::minutes>(
        std::chrono::system_clock::now());
    std::optional<Instant> next;
    try {
      Watch();
      if (LoadSettings(workspace_.Root()).reminders) {
        workspace_.InvalidateIndex();
        const auto check = reminders_.Check(now);
        for (const auto& tag : check.remove) Remove(tag);
        for (const auto& one : check.show) Show(one);
        next = check.next;
      } else {
        for (const auto& tag : reminders_.Stop()) Remove(tag);
      }
    } catch (const std::exception& error) {
      std::cerr << "mandua-remind: " << error.what() << '\n';
      next = now + kRetry;
    }
    WakeAt(next);
  }

  // By the clock on the wall, which also counts while the computer sleeps.
  void WakeAt(const std::optional<Instant>& next) const {
    if (timer_ < 0) return;
    itimerspec when{};
    // Without a next one, it only hears that the clock was set.
    when.it_value.tv_sec =
        next ? std::chrono::system_clock::to_time_t(*next)
             : std::time(nullptr) + std::time_t{10} * 365 * 24 * 60 * 60;
    timerfd_settime(timer_, TFD_TIMER_ABSTIME | TFD_TIMER_CANCEL_ON_SET, &when,
                    nullptr);
  }

  // Follows the folders of the notes, and what else changes what is told.
  void Watch() {
    // GLib looks every few seconds for a file that is not there, so of one that
    // may be missing it is the folder that is followed.
    std::set<fs::path> wanted = {workspace_.Root()};
    std::error_code error;
    for (const fs::path& path :
         {fs::path("/etc/localtime"), workspace_.Root() / kOwnFolder}) {
      if (fs::exists(path, error)) wanted.insert(path);
    }
    for (fs::recursive_directory_iterator it(workspace_.Root(), error), end;
         !error && it != end; it.increment(error)) {
      const bool hidden = it->path().filename().string().starts_with('.');
      std::error_code ignored;
      if (!it->is_directory(ignored) || it->is_symlink(ignored)) continue;
      if (hidden) {
        it.disable_recursion_pending();
      } else {
        wanted.insert(it->path());
      }
    }
    for (auto it = watched_.begin(); it != watched_.end();) {
      if (wanted.erase(it->first) > 0) {
        ++it;
      } else {
        Forget(it->second);
        it = watched_.erase(it);
      }
    }
    for (const auto& path : wanted) {
      GFile* file = g_file_new_for_path(path.c_str());
      GFileMonitor* monitor =
          g_file_monitor(file, G_FILE_MONITOR_NONE, nullptr, nullptr);
      g_object_unref(file);
      if (monitor == nullptr) continue;
      g_signal_connect(monitor, "changed",
                       G_CALLBACK(+[](GFileMonitor*, GFile* changed, GFile*,
                                      GFileMonitorEvent event, gpointer self) {
                         if (event == G_FILE_MONITOR_EVENT_ATTRIBUTE_CHANGED)
                           return;
                         gchar* path = g_file_get_path(changed);
                         const fs::path file = path != nullptr ? path : "";
                         g_free(path);
                         const auto name = file.filename().string();
                         if (name.starts_with('.')) return;
                         // Of ours, the rest is what is remembered.
                         if (file.parent_path().filename() == kOwnFolder &&
                             name != "settings") {
                           return;
                         }
                         static_cast<Impl*>(self)->Soon();
                       }),
                       this);
      watched_.emplace(path, monitor);
    }
  }

  void Forget(GFileMonitor* monitor) {
    g_signal_handlers_disconnect_by_data(monitor, this);
    g_file_monitor_cancel(monitor);
    g_object_unref(monitor);
  }

  // What the desktop can do with notifications.
  void Ask() {
    if (asked_) return;
    GVariant* answer = g_dbus_connection_call_sync(
        bus_, kDesktop, kDesktopPath, kDesktop, "GetCapabilities", nullptr,
        G_VARIANT_TYPE("(as)"), G_DBUS_CALL_FLAGS_NONE, 3000, nullptr, nullptr);
    if (answer == nullptr) return;
    asked_ = true;
    GVariantIter* all = nullptr;
    const gchar* one = nullptr;
    g_variant_get(answer, "(as)", &all);
    while (g_variant_iter_next(all, "&s", &one) != 0) {
      if (g_str_equal(one, "actions")) buttons_ = true;
      if (g_str_equal(one, "body-markup")) markup_ = true;
    }
    g_variant_iter_free(all);
    g_variant_unref(answer);
  }

  void Show(const Reminder& one) {
    Ask();
    GVariantBuilder actions;
    g_variant_builder_init(&actions, G_VARIANT_TYPE("as"));
    const auto add = [&actions](const char* key, const std::string& label) {
      g_variant_builder_add(&actions, "s", key);
      g_variant_builder_add(&actions, "s", label.c_str());
    };
    if (buttons_) {
      add("default", Tr("Open"));
      if (one.count == 1) {
        add("done", Tr("Done"));
        add("later", Tr("In an hour"));
      }
    }
    GVariantBuilder hints;
    g_variant_builder_init(&hints, G_VARIANT_TYPE("a{sv}"));
    g_variant_builder_add(&hints, "{sv}", "desktop-entry",
                          g_variant_new_string("mandua"));
    const auto body = markup_ ? Escaped(one.body) : one.body;
    GError* error = nullptr;
    GVariant* answer = g_dbus_connection_call_sync(
        bus_, kDesktop, kDesktopPath, kDesktop, "Notify",
        // It stays until the user has seen it.
        g_variant_new("(susssasa{sv}i)", "Mandu'a", 0U, "mandua",
                      one.title.c_str(), body.c_str(), &actions, &hints, 0),
        G_VARIANT_TYPE("(u)"), G_DBUS_CALL_FLAGS_NONE, 5000, nullptr, &error);
    if (answer == nullptr) {
      std::cerr << "mandua-remind: " << error->message << '\n';
      g_error_free(error);
      return;
    }
    guint32 number = 0;
    g_variant_get(answer, "(u)", &number);
    g_variant_unref(answer);
    shown_[number] = one.tag;
  }

  void Remove(const std::string& tag) {
    for (auto it = shown_.begin(); it != shown_.end(); ++it) {
      if (it->second != tag) continue;
      g_dbus_connection_call(
          bus_, kDesktop, kDesktopPath, kDesktop, "CloseNotification",
          g_variant_new("(u)", it->first), nullptr, G_DBUS_CALL_FLAGS_NONE, -1,
          nullptr, nullptr, nullptr);
      shown_.erase(it);
      return;
    }
  }

  void Hear(const std::string& signal, GVariant* values) {
    guint32 number = 0;
    const gchar* text = nullptr;
    if (signal == "NotificationClosed") {
      guint32 why = 0;
      g_variant_get(values, "(uu)", &number, &why);
      shown_.erase(number);
      return;
    }
    if (signal != "ActionInvoked" && signal != "ActivationToken") return;
    g_variant_get(values, "(u&s)", &number, &text);
    const auto found = shown_.find(number);
    if (found == shown_.end()) return;
    if (signal == "ActivationToken") {
      token_ = text;
      return;
    }
    Act(text, found->second);
  }

  // `tag` is a copy, as what is shown changes on the way.
  void Act(const std::string& action, const std::string tag) {
    const auto token = std::exchange(token_, {});
    try {
      if (action == "later") {
        reminders_.Later(tag, std::chrono::floor<std::chrono::minutes>(
                                  std::chrono::system_clock::now()));
        Remove(tag);
        return Look();
      }
      if (action == "done") {
        if (handlers_.save && !handlers_.save()) return;
        // If it is not as it was, the user has to look.
        if (!reminders_.Done(tag, Now().day)) return handlers_.open(tag, token);
        Remove(tag);
        if (handlers_.changed) handlers_.changed();
        return Look();
      }
      handlers_.open(tag, token);
    } catch (const std::exception& error) {
      std::cerr << "mandua-remind: " << error.what() << '\n';
    }
  }

  Workspace& workspace_;
  Reminders reminders_;
  Role role_;
  Handlers handlers_;
  GDBusConnection* bus_ = nullptr;
  guint owning_ = 0;
  guint door_ = 0;
  guint object_ = 0;
  guint heard_ = 0;
  guint pause_ = 0;
  guint ticking_ = 0;
  int timer_ = -1;
  // Whether it is the one that tells.
  bool first_ = false;
  bool asked_ = false;
  bool buttons_ = false;
  bool markup_ = false;
  std::string token_;
  std::map<fs::path, GFileMonitor*> watched_;
  // Tags by the number that the desktop gave.
  std::map<guint32, std::string> shown_;
};

Notifier::Notifier(Workspace& workspace, Role role, Handlers handlers)
    : impl_(std::make_unique<Impl>(workspace, role, std::move(handlers))) {}

Notifier::~Notifier() = default;

void Notifier::Check() {
  impl_->Soon();
}

void StopBackground(const fs::path& root) {
  // An own connection, as that of the app may be waiting for the same name.
  gchar* address =
      g_dbus_address_get_for_bus_sync(G_BUS_TYPE_SESSION, nullptr, nullptr);
  if (address == nullptr) return;
  GDBusConnection* bus = g_dbus_connection_new_for_address_sync(
      address,
      static_cast<GDBusConnectionFlags>(
          G_DBUS_CONNECTION_FLAGS_AUTHENTICATION_CLIENT |
          G_DBUS_CONNECTION_FLAGS_MESSAGE_BUS_CONNECTION),
      nullptr, nullptr, nullptr);
  g_free(address);
  if (bus == nullptr) return;
  const auto name = BusName("Reminders", root);
  // Replaces the one that has it, and does not wait.
  constexpr guint32 flags = 2 | 4;
  GVariant* answer = g_dbus_connection_call_sync(
      bus, "org.freedesktop.DBus", "/org/freedesktop/DBus",
      "org.freedesktop.DBus", "RequestName",
      g_variant_new("(su)", name.c_str(), flags), nullptr,
      G_DBUS_CALL_FLAGS_NONE, 3000, nullptr, nullptr);
  if (answer != nullptr) g_variant_unref(answer);
  g_dbus_connection_close_sync(bus, nullptr, nullptr);
  g_object_unref(bus);
}

bool OpenInApp(const fs::path& root, const std::string& tag,
               const std::string& token) {
  GDBusConnection* bus = g_bus_get_sync(G_BUS_TYPE_SESSION, nullptr, nullptr);
  if (bus == nullptr) return false;
  const std::string face = std::string(kId) + ".App";
  GVariant* answer = g_dbus_connection_call_sync(
      bus, BusName("App", root).c_str(), kDoor, face.c_str(), "Open",
      g_variant_new("(ss)", tag.c_str(), token.c_str()), nullptr,
      G_DBUS_CALL_FLAGS_NO_AUTO_START, 3000, nullptr, nullptr);
  g_object_unref(bus);
  if (answer == nullptr) return false;
  g_variant_unref(answer);
  return true;
}

}  // namespace mandua::remind
