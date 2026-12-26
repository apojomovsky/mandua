#include "cli/status_command.h"

#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <utility>

#ifndef _WIN32
#include <unistd.h>
#endif

#include <nlohmann/json.hpp>

#include "mandua/files.h"
#include "mandua/notes_folder.h"
#include "mandua/settings.h"
#include "mandua/sync/http.h"
#include "mandua/sync/status.h"
#include "mandua/sync/sync.h"
#include "mandua/workspace.h"

namespace mandua {
namespace {

namespace fs = std::filesystem;
using Json = nlohmann::json;

constexpr const char* kClaude = "Claude Code";
// Where the second column of the report starts.
constexpr std::size_t kColumn = 15;

std::string ThisComputer() {
#ifndef _WIN32
  char name[256] = {};
  if (gethostname(name, sizeof(name) - 1) == 0) return name;
#endif
  return "unknown";
}

std::string Quoted(const fs::path& folder) {
  const auto shown = ShortPath(fs::absolute(folder));
  return shown.find(' ') == std::string::npos ? shown
                                              : '"' + folder.string() + '"';
}

// For a command: nothing if it is the folder used anyway.
std::string Named(const fs::path& folder) {
  return ShortPath(fs::absolute(folder)) == ShortPath(NotesFolder())
             ? ""
             : ' ' + Quoted(folder);
}

Finding LookAtServer(const fs::path& notes) {
  Finding found{"Server", "", ""};
  try {
    const auto config = sync::LoadConfig(notes);
    if (!config) {
      found.text = "none: these notes are on this computer only";
      found.fix = "mandua connect" + Named(notes);
      return found;
    }
    found.text = config->server.url;
    const auto vault = sync::Connect(config->server)->Vault();
    if (!vault || vault->id != config->key.vault_id) {
      found.text += " has other notes now";
      found.fix = "mandua connect" + Named(notes);
      return found;
    }
    found.text += " answers";
    if (const auto at = sync::LastSynchronized(notes)) {
      sync::AutoStatus status;
      status.state = sync::AutoState::kIdle;
      status.synced_at = at;
      found.text += ". " + sync::StatusLabel(status, true,
                                             std::chrono::system_clock::now());
    } else {
      found.text += ", but nothing was synchronized yet";
      found.fix = "mandua sync" + Named(notes);
    }
    if (!LoadSettings(notes).auto_sync) {
      found.text += ". Automatic sync is off";
    }
  } catch (const sync::Unreachable&) {
    found.text += " does not answer. Changes wait here until it does";
    found.fix =
        "check that its computer is on and in reach. If it has a new address: "
        "mandua connect" +
        Named(notes);
  } catch (const std::exception& error) {
    found.text += std::string(found.text.empty() ? "" : ": ") + error.what();
    found.fix = "mandua connect" + Named(notes);
  }
  return found;
}

// The folder named by the launcher that installing an agent writes.
std::string FolderOfLauncher(const fs::path& launcher) {
  for (const auto& line : ReadLines(launcher)) {
    if (line.starts_with("notes='") && line.ends_with('\'')) {
      return line.substr(7, line.size() - 8);
    }
  }
  return {};
}

}  // namespace

std::optional<Finding> LookAtAgent(const std::string& config,
                                   const fs::path& notes) {
  const auto json = Json::parse(config, nullptr, false);
  if (!json.is_object()) return std::nullopt;
  const auto entry = json.value("mcpServers", Json::object());
  if (!entry.is_object() || !entry.contains("mandua")) return std::nullopt;
  const auto& ours = entry.at("mandua");
  Finding found{kClaude, "", ""};
  if (!ours.is_object() || !ours.value("command", Json()).is_string()) {
    return std::nullopt;
  }
  const auto command =
      PathFromUtf8(ours.value("command", Json()).get<std::string>());
  if (command.is_absolute() && !fs::exists(command)) {
    found.text = "its program is not on this computer: " + command.string();
    found.fix = "mandua agent install";
    return found;
  }
  std::string folder;
  bool read_only = false;
  const auto arguments = ours.value("args", Json::array());
  for (std::size_t i = 0; arguments.is_array() && i < arguments.size(); ++i) {
    if (!arguments[i].is_string()) continue;
    const auto text = arguments[i].get<std::string>();
    if (text == "--read-only") {
      read_only = true;
    } else if (text != "mcp") {
      folder = text;
    }
  }
  if (folder.empty()) folder = FolderOfLauncher(command);
  const auto used = folder.empty() ? NotesFolder() : PathFromUtf8(folder);
  found.text = "uses " + ShortPath(used) +
               (read_only ? ", and can only read" : ", and can change notes");
  std::error_code ignored;
  if (ShortPath(used) != ShortPath(fs::absolute(notes)) &&
      !fs::equivalent(used, notes, ignored)) {
    found.text += ". That is another folder";
    found.fix = "mandua agent install" + Named(notes);
  }
  return found;
}

std::vector<Finding> LookAtEverything(const fs::path& notes) {
  std::vector<Finding> found = {{"This computer", ThisComputer(), ""}};
  Finding folder{"Notes", ShortPath(fs::absolute(notes)), ""};
  if (!fs::is_directory(notes)) {
    folder.text += " does not exist";
    folder.fix = "mandua folder <folder>, to choose where your notes are";
    found.push_back(std::move(folder));
    return found;
  }
  const auto count = Workspace(notes).Notes().size();
  folder.text +=
      ", " + std::to_string(count) + (count == 1 ? " note" : " notes");
  found.push_back(std::move(folder));
  found.push_back(LookAtServer(notes));

  const char* home = std::getenv("HOME");
  std::ifstream input(fs::path(home == nullptr ? "" : home) / ".claude.json",
                      std::ios::binary);
  if (!input) return found;
  const std::string config((std::istreambuf_iterator<char>(input)),
                           std::istreambuf_iterator<char>());
  auto agent = LookAtAgent(config, notes);
  found.push_back(agent ? std::move(*agent)
                        : Finding{kClaude,
                                  "does not use Mandu'a (mandua agent install "
                                  "adds it)",
                                  ""});
  return found;
}

int StatusCommand(const fs::path& notes) {
  bool wrong = false;
  for (const auto& finding : LookAtEverything(notes)) {
    std::cout << finding.subject
              << std::string(kColumn - finding.subject.size(), ' ')
              << finding.text << '\n';
    if (finding.fix.empty()) continue;
    wrong = true;
    std::cout << std::string(kColumn, ' ') << "Fix: " << finding.fix << '\n';
  }
  std::cout << (wrong ? "\nSomething needs your attention.\n"
                      : "\nEverything is fine.\n");
  return wrong ? 1 : 0;
}

}  // namespace mandua
