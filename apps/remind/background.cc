#include "remind/background.h"

#include <glib.h>
#include <unistd.h>

#include <cstdlib>
#include <fstream>
#include <stdexcept>
#include <system_error>

#include "mandua/files.h"
#include "mandua/language.h"
#include "mandua/notes_folder.h"
#include "mandua/places.h"

#include "remind/notifier.h"

namespace mandua::remind {
namespace {

namespace fs = std::filesystem;

constexpr std::string_view kRemind = "mandua-remind";

fs::path Entry(std::string_view name) {
  return CurrentPlaces().config.parent_path() / "autostart" /
         (std::string(name) + ".desktop");
}

// As a word of a desktop entry, which has two kinds of escapes.
std::string Quoted(const std::string& word) {
  std::string quoted = "\"";
  for (const char c : word) {
    if (c == '\\') {
      quoted += "\\\\\\\\";
    } else if (c == '%') {
      quoted += "%%";
    } else {
      if (c == '"' || c == '`' || c == '$') quoted += "\\\\";
      quoted += c;
    }
  }
  return quoted + '"';
}

fs::path Self() {
  std::error_code ignored;
  return fs::read_symlink("/proc/self/exe", ignored);
}

// The AppImage that this is in, if any. It is mounted at another place each
// time, and only while its first program runs, so others start it anew.
std::string Image() {
  const char* image = std::getenv("APPIMAGE");
  const char* mounted = std::getenv("APPDIR");
  const bool within = image != nullptr && mounted != nullptr &&
                      *mounted != '\0' &&
                      Self().string().starts_with(std::string(mounted) + '/');
  return within ? image : "";
}

}  // namespace

std::vector<std::string> DesktopCommand() {
  const auto image = Image();
  if (!image.empty()) return {image};
  return {(Self().parent_path() / "mandua-gui").string()};
}

std::vector<std::string> BackgroundCommand() {
  if (!CanStartWithSession()) return {};
  const auto image = Image();
  if (!image.empty()) return {image, "remind", "run"};
  std::error_code ignored;
  const auto program = Self().parent_path() / "mandua-remind";
  if (!fs::exists(program, ignored)) return {};
  return {program.string(), "run"};
}

bool CanStartWithSession() {
  return CurrentPlaces().shown_notes.empty() &&
         CurrentPlaces().shown_home.empty();
}

bool StartsWithSession(std::string_view name) {
  std::ifstream file(Entry(name));
  if (!file) return false;
  for (std::string line; std::getline(file, line);) {
    // How desktops turn one off without removing it.
    if (line == "Hidden=true" || line == "X-GNOME-Autostart-enabled=false") {
      return false;
    }
  }
  return true;
}

void StartWithSession(std::string_view name, const std::string& title,
                      const std::vector<std::string>& command) {
  std::string line;
  for (const auto& word : command) {
    line += (line.empty() ? "" : " ") + Quoted(word);
  }
  WriteFileAtomically(Entry(name),
                      "[Desktop Entry]\nType=Application\nName=" + title +
                          "\nExec=" + line +
                          "\nIcon=mandua\nNoDisplay=true\nTerminal=false\n");
}

void DoNotStartWithSession(std::string_view name) {
  std::error_code error;
  fs::remove(Entry(name), error);
  if (error) {
    throw std::runtime_error(
        Tr("Cannot remove {0}: {1}", Entry(name).string(), error.message()));
  }
}

bool InBackground() {
  return StartsWithSession(kRemind);
}

void TurnOnBackground() {
  const auto command = BackgroundCommand();
  if (command.empty()) {
    throw std::runtime_error(
        Tr("Reminders with Mandu'a closed need it to be installed"));
  }
  StartWithSession(kRemind, Tr("Reminders of Mandu'a"), command);
  std::vector<char*> words;
  words.reserve(command.size() + 1);
  for (const auto& word : command) {
    words.push_back(const_cast<char*>(word.c_str()));
  }
  words.push_back(nullptr);
  GError* error = nullptr;
  const auto alone = [](gpointer) {
    // It outlives the terminal and the app that started it.
    static_cast<void>(setsid());
  };
  if (g_spawn_async(nullptr, words.data(), nullptr,
                    static_cast<GSpawnFlags>(G_SPAWN_STDOUT_TO_DEV_NULL |
                                             G_SPAWN_STDERR_TO_DEV_NULL),
                    alone, nullptr, nullptr, &error) == 0) {
    const std::string why = error->message;
    g_error_free(error);
    throw std::runtime_error(why);
  }
}

void TurnOffBackground() {
  StopBackground(NotesFolder());
  DoNotStartWithSession(kRemind);
}

}  // namespace mandua::remind
