#include <gio/gio.h>
#include <glib-unix.h>
#include <unistd.h>

#include <csignal>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

#include "mandua/language.h"
#include "mandua/notes_folder.h"
#include "mandua/places.h"
#include "mandua/settings.h"
#include "mandua/workspace.h"

#include "remind/background.h"
#include "remind/notifier.h"

namespace {

namespace fs = std::filesystem;
using mandua::Tr;

// While the folder of the notes is not there.
constexpr guint kLookEverySeconds = 5;

// Opens the desktop app at a task, unless one is open already.
void Open(const fs::path& root, const std::string& tag,
          const std::string& token) {
  if (mandua::remind::OpenInApp(root, tag, token)) return;
  auto command = mandua::remind::DesktopCommand();
  command.push_back("--reminder=" + tag);
  gchar** environment = g_get_environ();
  if (!token.empty()) {
    environment = g_environ_setenv(environment, "DESKTOP_STARTUP_ID",
                                   token.c_str(), TRUE);
  }
  std::vector<char*> words;
  words.reserve(command.size() + 1);
  for (auto& word : command) words.push_back(word.data());
  words.push_back(nullptr);
  g_spawn_async(nullptr, words.data(), environment, G_SPAWN_DEFAULT, nullptr,
                nullptr, nullptr, nullptr);
  g_strfreev(environment);
}

int Run() {
  // Nothing of the desktop is needed but its bus.
  setenv("GIO_USE_VFS", "local", 1);
  setenv("GSETTINGS_BACKEND", "memory", 1);
  const auto root = mandua::NotesFolder();
  GMainLoop* loop = g_main_loop_new(nullptr, FALSE);
  const auto quit = [](gpointer ending) -> gboolean {
    g_main_loop_quit(static_cast<GMainLoop*>(ending));
    return G_SOURCE_CONTINUE;
  };
  g_unix_signal_add(SIGTERM, quit, loop);
  g_unix_signal_add(SIGINT, quit, loop);
  mandua::remind::Handlers handlers;
  handlers.open = [&root](const std::string& tag, const std::string& token) {
    Open(root, tag, token);
  };
  handlers.replaced = [loop] {
    g_main_loop_quit(loop);
  };
  // The user may choose another folder.
  bool moved = false;
  // The folder, as GLib looks every few seconds for a file that is not there.
  const auto folder = mandua::ConfigPath().parent_path();
  std::error_code ignored;
  fs::create_directories(folder, ignored);
  GFile* file = g_file_new_for_path(folder.c_str());
  GFileMonitor* choice =
      g_file_monitor(file, G_FILE_MONITOR_NONE, nullptr, nullptr);
  g_object_unref(file);
  struct Choice {
    const fs::path& root;
    bool& moved;
    GMainLoop* loop;
  } chosen{root, moved, loop};
  if (choice != nullptr) {
    g_signal_connect(choice, "changed",
                     G_CALLBACK(+[](GFileMonitor*, GFile*, GFile*,
                                    GFileMonitorEvent, gpointer data) {
                       const auto& it = *static_cast<Choice*>(data);
                       if (mandua::NotesFolder() == it.root) return;
                       it.moved = true;
                       g_main_loop_quit(it.loop);
                     }),
                     &chosen);
  }
  std::error_code gone;
  if (!fs::is_directory(root, gone)) {
    // It may be on a disk that is not connected yet. Once there, all begins
    // again, as the settings are there too.
    const guint looking = g_timeout_add_seconds(
        kLookEverySeconds,
        [](gpointer data) -> gboolean {
          const auto& it = *static_cast<Choice*>(data);
          std::error_code missing;
          it.moved = fs::is_directory(it.root, missing);
          // Whoever turns it off cannot find it yet.
          if (it.moved || !mandua::remind::InBackground()) {
            g_main_loop_quit(it.loop);
          }
          return G_SOURCE_CONTINUE;
        },
        &chosen);
    g_main_loop_run(loop);
    g_source_remove(looking);
  } else {
    mandua::Workspace workspace(root);
    const mandua::remind::Notifier notifier(
        workspace, mandua::remind::Role::kBackground, handlers);
    g_main_loop_run(loop);
  }
  if (choice != nullptr) g_object_unref(choice);
  g_main_loop_unref(loop);
  if (!moved) return 0;
  const auto self = fs::read_symlink("/proc/self/exe").string();
  execl(self.c_str(), self.c_str(), "run", nullptr);
  return 1;
}

int Command(const std::string& what) {
  if (what == "run") return Run();
  if (what == "on") {
    mandua::remind::TurnOnBackground();
  } else if (what == "off") {
    mandua::remind::TurnOffBackground();
  } else if (what != "status") {
    std::cerr << "mandua remind [on|off]\n";
    return 2;
  }
  std::cout << (mandua::remind::InBackground()
                    ? Tr("Tasks remind also when Mandu'a is closed.")
                    : Tr("Tasks remind only while the desktop app is open."))
            << '\n';
  return 0;
}

}  // namespace

int main(int argc, char** argv) {
  try {
    mandua::SetPlaces(mandua::PlacesOfUser());
    mandua::Speak(mandua::LoadSettings(mandua::NotesFolder()).language);
    return Command(argc == 1 ? "status" : argc == 2 ? argv[1] : "");
  } catch (const std::exception& error) {
    std::cerr << "mandua-remind: " << error.what() << '\n';
    return 1;
  }
}
