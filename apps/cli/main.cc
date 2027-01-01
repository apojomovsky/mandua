#include <fcntl.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <filesystem>
#include <iostream>
#include <iterator>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include "mandua/about.h"
#include "mandua/dates.h"
#include "mandua/files.h"
#include "mandua/language.h"
#include "mandua/markdown_store.h"
#include "mandua/notes_folder.h"
#include "mandua/places.h"
#include "mandua/search_index.h"
#include "mandua/settings.h"
#include "mandua/sync/joiner.h"
#include "mandua/sync/sync.h"
#include "mandua/tasks.h"
#include "mandua/workspace.h"

#include "cli/status_command.h"
#include "cli/sync_command.h"

namespace {

using mandua::Mark;
using mandua::Tr;
namespace fs = std::filesystem;

using Words = std::vector<std::string>;

constexpr const char* kUsage = Mark(
    R"(Mandu'a keeps your notes as Markdown files, on your computers only.

  mandua [folder]               Open the terminal app; also mandua tui
  mandua gui [folder]           Open the desktop app
  mandua folder [folder]        Show or choose the folder of your notes
  mandua connect [folder]       Connect it to your server
  mandua sync [folder]          Synchronize now
  mandua status [folder]        Tell how everything is
  mandua pdf <note> [file]      Export a note; see mandua pdf help
  mandua copy [file]            Save all your notes to one file
  mandua bring-back <file>      Add the notes of such a file; replaces none
  mandua trash                  List what is in the trash
  mandua trash restore <name>   Put back a note or folder
  mandua trash empty [--yes]    Erase all of it for good
  mandua today                  List what is due
  mandua tasks [list]           List your lists of tasks, or one of them
  mandua add <task>             Add a task, such as "Pay rent friday 9pm"
  mandua remind on|off          Remind of tasks also with Mandu'a closed

  mandua agent install          Let AI agents of this computer use the notes
  mandua agent install you@host    or those of another
      --read-only  --dir <folder there>  --setup  --yes
  mandua agent uninstall [you@host]

  mandua server install you@host   Install or update a server
      --dir <folder there>  --address <host>  --port <n>  --listen <address>
  mandua server code|backup|restore|uninstall [you@host]
      --file <copy>

  mandua mcp [--read-only] [folder]  The MCP server, which agents start
  mandua version

For scripts:
  mandua <folder> list|show|put|delete|restore|search [<note or phrase>]
  mandua <folder> sync [setup [<url> [--allow-http]]]
)");

int Usage() {
  std::cerr << Tr(kUsage);
  return 2;
}

int Wrong(const std::string& what) {
  std::cerr << "mandua: " << what << '\n' << Tr("See mandua help.") << '\n';
  return 2;
}

// The other programs are installed beside this one.
fs::path Beside(const char* name) {
  return fs::read_symlink("/proc/self/exe").parent_path() / name;
}

// How to call this program from anywhere: the link, if it is to this one.
fs::path Command() {
  const auto self = fs::read_symlink("/proc/self/exe");
  // An AppImage is mounted at another place each time. Others may have started
  // this program, so it has to be the one that it is in.
  const char* image = std::getenv("APPIMAGE");
  const char* mounted = std::getenv("APPDIR");
  if (image != nullptr && mounted != nullptr && *mounted != '\0' &&
      self.string().starts_with(std::string(mounted) + '/')) {
    return image;
  }
  const char* home = std::getenv("HOME");
  std::error_code ignored;
  for (const auto& link :
       {fs::path(home == nullptr ? "" : home) / ".local/bin/mandua",
        fs::path("/usr/bin/mandua")}) {
    if (fs::equivalent(link, self, ignored)) return link;
  }
  return self;
}

// Becomes another program; returns only if that fails.
int Become(const fs::path& program, const Words& arguments) {
  std::vector<std::string> all = {program.string()};
  all.insert(all.end(), arguments.begin(), arguments.end());
  std::vector<char*> raw;
  for (auto& word : all) raw.push_back(word.data());
  raw.push_back(nullptr);
  execv(program.c_str(), raw.data());
  throw std::runtime_error(
      Tr("Cannot start {0}: {1}", program.string(), std::strerror(errno)));
}

// Opens the desktop app and gives the terminal back.
int OpenDesktop(const fs::path& folder) {
  if (std::getenv("DISPLAY") == nullptr &&
      std::getenv("WAYLAND_DISPLAY") == nullptr) {
    return Wrong(Tr("the desktop app needs a graphical session"));
  }
  const auto program = Beside("mandua-gui");
  if (!fs::exists(program))
    return Wrong(Tr("the desktop app is not installed"));
  const pid_t child = fork();
  if (child < 0) throw std::runtime_error(Tr("Cannot start the desktop app"));
  if (child > 0) return 0;
  setsid();
  const int nowhere = open("/dev/null", O_RDWR);
  for (const int stream : {STDIN_FILENO, STDOUT_FILENO, STDERR_FILENO}) {
    if (nowhere >= 0) dup2(nowhere, stream);
  }
  return Become(program, {folder.string()});
}

int Connect(const fs::path& folder) {
  const auto shown = mandua::ShortPath(fs::absolute(folder));
  std::cout << Tr("Connecting {0} to your server.", shown) << '\n';
  if (std::getenv("MANDUA_CODE") != nullptr) {
    // It was given already.
  } else if (mandua::sync::NeedsPassphrase(folder)) {
    std::cout << Tr("It was connected with an earlier version: only your "
                    "passphrase is needed.")
              << '\n';
  } else {
    std::cout
        << Tr("Each device needs a new connection code. To get one: mandua "
              "server code\nyou@host, or Devices, Add a Computer in an app "
              "that "
              "is connected.")
        << '\n';
  }
  std::cout << std::flush;
  const int result = mandua::SyncCommand(folder, {"setup"});
  if (mandua::sync::LoadConfig(folder)) {
    std::cout
        << '\n'
        << Tr("Connected. From now on {0} synchronizes by itself while an "
              "app is open.",
              shown)
        << '\n';
  }
  return result;
}

int Folder(const Words& words) {
  const auto before = mandua::NotesFolder();
  if (words.empty()) {
    std::cout << before.string() << '\n';
    return 0;
  }
  fs::create_directories(words[0]);
  mandua::RememberNotesFolder(words[0]);
  const auto now = mandua::NotesFolder();
  std::cout << Tr("Your notes are now those in {0}.", mandua::ShortPath(now))
            << '\n';
  if (now != before && fs::exists(before)) {
    std::cout << Tr("Nothing was moved: the ones in {0} are still there.",
                    mandua::ShortPath(before))
              << '\n';
  }
  if (!mandua::sync::LoadConfig(now)) {
    std::cout
        << Tr("They are on this computer only. To connect them: mandua connect")
        << '\n';
  }
  return 0;
}

// Runs a script of the installation, which takes its options as variables.
// Address of the always-on device that keeps some notes; empty if there is
// none, or if it is this computer.
std::string ServerOf(const fs::path& notes) {
  try {
    const auto config = mandua::sync::LoadConfig(notes);
    if (!config) return {};
    auto host = config->server.url;
    host.erase(0, host.find("://") + 3);
    host = host.substr(0, host.find_first_of(":/"));
    return host.starts_with("127.") ? "" : host;
  } catch (const std::exception&) {
    return {};
  }
}

int Manage(const std::string& what, Words words) {
  if (words.empty()) return Usage();
  auto action = words[0];
  words.erase(words.begin());
  const bool agent = what == "agent";
  const Words actions =
      agent ? Words{"install", "uninstall"}
            : Words{"install", "code", "backup", "restore", "uninstall"};
  if (std::find(actions.begin(), actions.end(), action) == actions.end()) {
    return Wrong(Tr("there is no `{0} {1}`", what, action));
  }
  const Words flags = agent ? Words{"read-only", "setup", "yes"} : Words{"yes"};
  const Words values =
      agent ? Words{"dir"} : Words{"dir", "address", "port", "listen", "file"};
  // What a shell happens to have under these names means nothing here.
  for (const char* name : {"DIR", "ADDRESS", "PORT", "LISTEN", "FILE", "SETUP",
                           "READ_ONLY", "YES", "DATA", "TARGET"}) {
    unsetenv(name);
  }
  const auto set = [](std::string name, const std::string& value) {
    for (char& c : name) {
      if (c == '-') {
        c = '_';
      } else if (c >= 'a' && c <= 'z') {
        c = static_cast<char>(c - 'a' + 'A');
      }
    }
    setenv(name.c_str(), value.c_str(), 1);
  };
  std::string target;
  std::string directory;
  for (std::size_t i = 0; i < words.size(); ++i) {
    const auto& word = words[i];
    const auto name = word.starts_with("--") ? word.substr(2) : "";
    if (name.empty()) {
      if (!target.empty() || word.starts_with("-")) {
        return Wrong(Tr("what is `{0}`?", word));
      }
      target = word;
    } else if (std::find(flags.begin(), flags.end(), name) != flags.end()) {
      set(name, "1");
    } else if (std::find(values.begin(), values.end(), name) != values.end()) {
      if (++i == words.size()) return Wrong(Tr("{0} needs a value", word));
      if (name == "dir") directory = words[i];
      set(name, words[i]);
    } else {
      return Wrong(Tr("there is no option {0}", word));
    }
  }
  auto notes = mandua::NotesFolder();
  if (agent && target.empty()) {
    action = action == "install" ? "here" : "leave";
    if (!directory.empty()) notes = fs::absolute(directory);
  } else {
    set("target", target);
  }
  if (!agent) set("data", directory);
  const auto command = Command().string();
  setenv("MANDUA_COMMAND", command.c_str(), 1);
  setenv("NOTES", notes.c_str(), 1);
  setenv("KNOWN", agent ? "" : ServerOf(notes).c_str(), 1);
  setenv("CONNECT", "\"$MANDUA_COMMAND\" connect \"$NOTES\"", 1);
  const auto script = Beside("scripts") / (what + ".sh");
  if (!fs::exists(script)) {
    return Wrong(Tr("this needs the whole program, as it is installed"));
  }
  Words arguments = {script.string(), action};
  return Become("/bin/sh", arguments);
}

int Mcp(Words words) {
  // For programs, which report what is said here.
  mandua::Speak("en");
  Words options;
  for (auto word = words.begin(); word != words.end();) {
    if (*word == "--read-only") {
      options = {*word};
      word = words.erase(word);
    } else {
      ++word;
    }
  }
  if (words.size() > 1) return Usage();
  const auto folder =
      words.empty() ? mandua::NotesFolder() : fs::path(words[0]);
  // Started by a program, so a folder that is gone must not come back empty.
  if (!fs::is_directory(folder)) {
    return Wrong(folder.string() + " does not exist; see mandua status");
  }
  options.insert(options.begin(), folder.string());
  return Become(Beside("mandua-mcp"), options);
}

// Lists what is due in all notes.
int SaveCopy(const Words& words) {
  const auto path =
      words.empty() ? mandua::UsualCopyPath() : mandua::CopyPathOf(words[0]);
  // Nobody is asked here, so what is there stays.
  if (fs::exists(path)) {
    return Wrong(Tr("{0} exists already", mandua::ShortPath(path)));
  }
  const auto copied = mandua::Workspace(mandua::NotesFolder()).SaveCopy(path);
  std::cout << mandua::Told(copied, mandua::ShortPath(path)) << '\n'
            << Tr(mandua::kCopyWarning) << '\n';
  return 0;
}

int BringBack(const std::string& file) {
  std::cout << mandua::Told(mandua::Workspace(mandua::NotesFolder())
                                .BringBackCopy(mandua::TypedPath(file)))
            << '\n';
  return 0;
}

std::string Joined(const Words& words) {
  std::string text;
  for (const auto& word : words) text += (text.empty() ? "" : " ") + word;
  return text;
}

// Lists the trash, puts back the latest with a name, or erases all of it.
int Trash(const Words& words) {
  mandua::Workspace workspace(mandua::NotesFolder());
  const auto things = workspace.InTrash();
  if (words.empty()) {
    for (const auto& thing : things) {
      std::cout << thing.path << (thing.folder ? "/" : "");
      if (thing.deleted) {
        const auto when = mandua::MomentOf(
            std::chrono::floor<std::chrono::minutes>(*thing.deleted));
        std::cout << "  " << mandua::FullDate({when.day, when.time});
      }
      std::cout << '\n';
    }
    if (things.empty()) std::cout << Tr("The trash is empty") << '\n';
    return 0;
  }
  if (words[0] == "restore" && words.size() > 1) {
    const auto name = Joined({words.begin() + 1, words.end()});
    for (const auto& thing : things) {
      if (thing.path != name && thing.path != name + ".md" &&
          thing.path + "/" != name) {
        continue;
      }
      const auto back = workspace.RestoreTrashed(thing.id);
      if (!back) continue;
      std::cout << (back->already ? Tr("It was already back: {0}", back->path)
                                  : Tr("Restored {0}", back->path))
                << '\n';
      return 0;
    }
    std::cerr << Tr("There is nothing with that name in the trash") << '\n';
    return 1;
  }
  const bool yes = words.size() == 2 && words[1] == "--yes";
  if (words[0] != "empty" || (words.size() > 1 && !yes)) return Usage();
  if (things.empty()) {
    std::cout << Tr("The trash is empty") << '\n';
    return 0;
  }
  if (!yes) {
    std::cout << Tr("Erase {0} for good from this computer? [y/N] ",
                    things.size())
              << std::flush;
    std::string answer;
    std::getline(std::cin, answer);
    if (answer.empty() ||
        std::string_view("yYsS").find(answer[0]) == std::string_view::npos) {
      std::cout << Tr("Nothing was erased") << '\n';
      return 1;
    }
  }
  // Only what was there when asking.
  int erased = 0;
  for (const auto& thing : things) erased += workspace.EraseTrashed(thing.id);
  std::cout << Tr("Erased from this computer: {0}", erased) << '\n';
  return 0;
}

int Today() {
  const auto now = mandua::Now();
  mandua::Workspace workspace(mandua::NotesFolder());
  const auto agenda = workspace.DueTasks(now.day);
  const auto list = [](const std::string& title,
                       const std::vector<mandua::DueTask>& tasks, bool day) {
    if (tasks.empty()) return;
    std::cout << title << '\n';
    for (const auto& [id, task] : tasks) {
      std::cout << "  " << task.title;
      if (day) std::cout << "  " << mandua::ShortDay(task.due->day);
      if (task.due->time) {
        std::cout << "  " << mandua::WriteTime(*task.due->time);
      }
      std::cout << "  (" << id << ")\n";
    }
  };
  list(Tr("Overdue"), agenda.overdue, /*day=*/true);
  list(Tr("Today"), agenda.today, /*day=*/false);
  list(Tr("Next 7 days"), agenda.soon, /*day=*/true);
  if (agenda.overdue.empty() && agenda.today.empty() && agenda.soon.empty()) {
    std::cout << Tr("Nothing is due") << '\n';
  }
  return 0;
}

int Add(const Words& words) {
  const auto text = Joined(words);
  const auto folder = mandua::NotesFolder();
  const std::string note(mandua::kInbox);
  const auto line =
      mandua::Workspace(folder).AddTask(note, text, mandua::Now());
  const auto due = mandua::DueAt(line, 0);
  const auto name = mandua::TaskListName(note);
  std::cout << (due ? Tr("Added to {0}: {1}", name,
                         mandua::WithRemind(
                             mandua::DateLabel(*due, mandua::Now()), *due))
                    : Tr("Added to {0}", name))
            << '\n';
  return 0;
}

// Lists what is to be done in the lists, or in the one with that name.
int Tasks(const Words& words) {
  const auto wanted = Joined(words);
  const auto now = mandua::Now();
  mandua::Workspace workspace(mandua::NotesFolder());
  auto lists = workspace.TaskLists();
  lists.insert(lists.begin(), std::string(mandua::kInbox));
  const auto tasks = workspace.Tasks();
  bool found = false;
  for (const auto& list : lists) {
    const auto name = mandua::TaskListName(list);
    if (!wanted.empty() && wanted != name) continue;
    found = true;
    std::cout << name << '\n';
    for (const auto& [id, task] : tasks) {
      if (id != list) continue;
      std::cout << "  " << task.title;
      if (task.due) std::cout << "  " << mandua::DateLabel(*task.due, now);
      std::cout << '\n';
    }
  }
  if (found) return 0;
  std::cerr << Tr("There is no list with that name") << '\n';
  return 1;
}

bool IsHelp(std::string_view word) {
  return word == "help" || word == "--help" || word == "-h";
}

// Empty if the words are not a command of today.
std::optional<int> RunCommand(const Words& words) {
  if (words.empty()) {
    return Become(Beside("mandua-tui"), {mandua::NotesFolder().string()});
  }
  const auto& name = words[0];
  const Words rest(words.begin() + 1, words.end());
  // Asked of any command, it changes nothing.
  if (IsHelp(name) || (!rest.empty() && rest[0] != "help" && IsHelp(rest[0]))) {
    std::cout << Tr(kUsage);
    return 0;
  }
  if (name == "version" || name == "--version") {
    const auto build = mandua::AboutBuild();
    std::cout << "Mandu'a " << build.version << " (" << build.commit << ")\n";
    return 0;
  }
  // What a task says may begin like an option.
  const Words without = {"folder", "copy", "bring-back", "tasks", "gui",
                         "tui",    "sync", "connect",    "status"};
  if (!rest.empty() && rest[0].starts_with("-") &&
      std::find(without.begin(), without.end(), name) != without.end()) {
    return Wrong(Tr("there is no option {0}", rest[0]));
  }
  if (name == "agent" || name == "server") return Manage(name, rest);
  if (name == "mcp") return Mcp(rest);
  if (name == "today" && rest.empty()) return Today();
  if (name == "copy" && rest.size() < 2) return SaveCopy(rest);
  if (name == "bring-back" && rest.size() == 1) return BringBack(rest[0]);
  if (name == "add" && !rest.empty()) return Add(rest);
  if (name == "tasks") return Tasks(rest);
  if (name == "trash") return Trash(rest);
  if (name == "remind") return Become(Beside("mandua-remind"), rest);
  if (name == "pdf") return Become(Beside("mandua-pdf"), rest);
  if (name == "today" || name == "add" || name == "copy" ||
      name == "bring-back") {
    return Usage();
  }
  const bool known = name == "gui" || name == "tui" || name == "folder" ||
                     name == "connect" || name == "sync" || name == "status";
  if (!known) {
    if (words.size() > 1) return std::nullopt;
    if (!fs::is_directory(name)) {
      return Wrong(Tr("`{0}` is neither a command nor a folder", name));
    }
    return Become(Beside("mandua-tui"), {name});
  }
  if (rest.size() > 1) return Usage();
  if (name == "folder") return Folder(rest);
  const auto folder = rest.empty() ? mandua::NotesFolder() : fs::path(rest[0]);
  if (name == "gui") return OpenDesktop(folder);
  if (name == "tui") {
    return Become(Beside("mandua-tui"), {folder.string()});
  }
  if (mandua::IsMissing(folder)) {
    std::cerr << Tr("Your notes folder is not here") << '\n'
              << mandua::TellMissing(folder) << '\n'
              << Tr("To use another one: mandua folder <path>") << '\n';
    return 1;
  }
  mandua::KeepNotesFolder(folder);
  if (name == "connect") return Connect(folder);
  if (name == "status") return mandua::StatusCommand(folder);
  return mandua::SyncCommand(folder, {});
}

int Run(int argc, char** argv) {
  if (const auto result = RunCommand({argv + 1, argv + argc})) return *result;
  const std::string_view command(argv[2]);
  if (command == "sync") {
    return mandua::SyncCommand(argv[1], {argv + 3, argv + argc});
  }
  // The others are for scripts, which may read what is said.
  mandua::Speak("en");
  const bool alone = command == "list" || command == "restore";
  if ((alone && argc != 3) ||
      ((command == "show" || command == "put" || command == "delete" ||
        command == "search") &&
       argc != 4) ||
      (!alone && command != "show" && command != "put" && command != "delete" &&
       command != "search")) {
    return Usage();
  }
  // Only writing makes a folder; elsewhere it is a name with a mistake.
  if (command != "put" && !fs::is_directory(argv[1])) {
    std::cerr << Tr("{0} does not exist", argv[1]) << '\n';
    return 1;
  }
  if (command == "restore") {
    const auto restored = mandua::Workspace(argv[1]).RestoreLast();
    if (!restored) {
      std::cerr << mandua::Tr("There is nothing to restore") << '\n';
      return 1;
    }
    std::cout << restored->path << '\n';
    return 0;
  }
  const mandua::MarkdownStore store(argv[1]);
  if (command == "list") {
    for (const auto& id : store.List()) std::cout << id << '\n';
  } else if (command == "show") {
    const auto note = store.Read(argv[3]);
    if (!note) {
      std::cerr << "Note not found: " << argv[3] << '\n';
      return 1;
    }
    std::cout << *note;
  } else if (command == "search") {
    mandua::SearchIndex index(std::filesystem::path(argv[1]) / ".mandua" /
                              "index.sqlite");
    index.Refresh(store);
    for (const auto& id : index.Search(argv[3])) std::cout << id << '\n';
  } else if (command == "put") {
    const std::string text((std::istreambuf_iterator<char>(std::cin)),
                           std::istreambuf_iterator<char>());
    if (std::cin.bad()) throw std::runtime_error("Cannot read standard input");
    store.Save(argv[3], text);
  } else if (!mandua::Workspace(argv[1]).Trash(argv[3])) {
    std::cerr << "Note not found: " << argv[3] << '\n';
    return 1;
  }
  if (!std::cout) throw std::runtime_error("Cannot write standard output");
  return 0;
}

}  // namespace

int main(int argc, char** argv) {
  try {
    mandua::SetPlaces(mandua::PlacesOfUser());
    mandua::Speak(mandua::LoadSettings(mandua::NotesFolder()).language);
    return Run(argc, argv);
  } catch (const std::exception& error) {
    std::cerr << "mandua: " << error.what() << '\n';
    return 1;
  }
}
