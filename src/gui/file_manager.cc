#include "gui/file_manager.h"

#include <wx/utils.h>

#include <cstdlib>
#include <memory>
#include <utility>

#ifdef __WXGTK__
#include <gio/gio.h>
#endif

namespace mandua::gui {
namespace {

constexpr const char* kHostNotes = "MANDUA_HOST_NOTES";

wxString Unavailable() {
  return "No file manager could be reached";
}

// Opens the folder with whatever the system uses, without selecting anything.
void OpenFolder(const std::filesystem::path& path, Reveal reveal,
                const std::function<void(const wxString&)>& failed) {
  const auto folder = reveal == Reveal::kFolder ? path : path.parent_path();
  // Paths of the host mean nothing to programs in the container.
  if (std::getenv(kHostNotes) != nullptr ||
      !wxLaunchDefaultApplication(wxString(folder.native()))) {
    failed(Unavailable());
  }
}

#ifdef __WXGTK__
struct Call {
  std::filesystem::path path;
  Reveal reveal;
  std::function<void(const wxString&)> failed;
};

template <typename T>
struct Unref {
  void operator()(T* object) const { g_object_unref(object); }
};

struct Free {
  void operator()(char* text) const { g_free(text); }
};

using Connection = std::unique_ptr<GDBusConnection, Unref<GDBusConnection>>;

// A connection of its own: the shared one ends the app when the bus goes away.
Connection Connect() {
  std::unique_ptr<char, Free> found;
  const char* address = std::getenv("MANDUA_SESSION_BUS");
  if (address == nullptr) {
    found.reset(
        g_dbus_address_get_for_bus_sync(G_BUS_TYPE_SESSION, nullptr, nullptr));
    address = found.get();
  }
  if (address == nullptr) return nullptr;
  return Connection(g_dbus_connection_new_for_address_sync(
      address,
      static_cast<GDBusConnectionFlags>(
          G_DBUS_CONNECTION_FLAGS_AUTHENTICATION_CLIENT |
          G_DBUS_CONNECTION_FLAGS_MESSAGE_BUS_CONNECTION),
      nullptr, nullptr, nullptr));
}

void Finish(GObject* source, GAsyncResult* result, gpointer data) {
  const std::unique_ptr<Call> call(static_cast<Call*>(data));
  GVariant* reply =
      g_dbus_connection_call_finish(G_DBUS_CONNECTION(source), result, nullptr);
  if (reply != nullptr) {
    g_variant_unref(reply);
  } else {
    OpenFolder(call->path, call->reveal, call->failed);
  }
}
#endif

}  // namespace

std::filesystem::path HostPath(const std::filesystem::path& root,
                               const std::filesystem::path& relative) {
  const char* host = std::getenv(kHostNotes);
  const auto base = host != nullptr ? std::filesystem::path(host)
                                    : std::filesystem::absolute(root);
  return relative.empty() ? base : base / relative;
}

void ShowInFileManager(const std::filesystem::path& path, Reveal reveal,
                       std::function<void(const wxString&)> failed) {
#ifdef __WXGTK__
  const std::unique_ptr<char, Free> uri(
      g_filename_to_uri(path.c_str(), nullptr, nullptr));
  if (const auto bus = uri ? Connect() : nullptr) {
    const char* uris[] = {uri.get(), nullptr};
    // The pending call keeps the connection.
    g_dbus_connection_call(
        bus.get(), "org.freedesktop.FileManager1",
        "/org/freedesktop/FileManager1", "org.freedesktop.FileManager1",
        reveal == Reveal::kFolder ? "ShowFolders" : "ShowItems",
        g_variant_new("(^ass)", uris, ""), nullptr, G_DBUS_CALL_FLAGS_NONE,
        10000, nullptr, Finish, new Call{path, reveal, std::move(failed)});
    return;
  }
#endif
  OpenFolder(path, reveal, failed);
}

}  // namespace mandua::gui
