#include "mandua/sync/status.h"

#include <algorithm>
#include <chrono>
#include <utility>
#include <vector>

#include "mandua/dates.h"
#include "mandua/language.h"
#include "mandua/sync/sync.h"

namespace mandua::sync {
namespace {

using Paths = std::vector<std::string>;

std::string Name(const std::string& path) {
  auto name = path.substr(path.find_last_of('/') + 1);
  if (name.ends_with(".md")) name.resize(name.size() - 3);
  return name;
}

// Names one file, or counts several. After another it goes on a sentence.
void Add(std::string& text, const char* first, const char* next,
         const Paths& paths) {
  if (paths.empty()) return;
  text +=
      Tr(text.empty() ? first : next,
         paths.size() == 1 ? Name(paths[0]) : Tr("{0} files", paths.size()));
}

std::string Ago(std::chrono::system_clock::duration passed) {
  using std::chrono::duration_cast;
  const auto minutes = duration_cast<std::chrono::minutes>(passed).count();
  // It looks far more often than this while it can.
  if (minutes < 10) return Tr("Up to date");
  if (minutes < 60) return Tr("Up to date {0} min ago", minutes);
  return Tr("Up to date {0} h ago", minutes / 60);
}

std::string Attention(std::size_t files) {
  return Trn(files, "{0} file needs a look", "{0} files need a look");
}

Moment Local(std::chrono::system_clock::time_point at) {
  return MomentOf(std::chrono::system_clock::to_time_t(at));
}

std::string Last(const std::filesystem::path& root, const AutoStatus& status,
                 std::chrono::system_clock::time_point now) {
  const auto at = status.synced_at ? status.synced_at : LastSynchronized(root);
  if (!at) return "";
  const auto then = Local(*at);
  if (then.day == Local(now).day) {
    return Tr("Last synchronized today at {0}", WriteTime(then.time));
  }
  return Tr("Last synchronized: {0}", FullDate({then.day, then.time}));
}

// Whether somebody chose that nothing goes over the internet.
bool OnlyAtHome(const std::filesystem::path& root) {
  try {
    const auto config = LoadConfig(root);
    return config && config->server.away.chosen &&
           config->server.away.relays.empty();
  } catch (const std::exception&) {
    return false;
  }
}

std::string Waiting(const std::filesystem::path& root, bool unreachable) {
  std::size_t count = 0;
  try {
    count = CountUnsent(root);
  } catch (const std::exception&) {
    // How many is the least of it.
  }
  if (count == 0) return Tr("You can go on writing.");
  return unreachable
             ? Trn(count,
                   "You can go on writing. {0} change will be sent as soon as "
                   "it answers.",
                   "You can go on writing. {0} changes will be sent as soon as "
                   "it answers.")
             : Trn(count, "{0} change waits to be sent.",
                   "{0} changes wait to be sent.");
}

}  // namespace

std::size_t CountTrouble(const Report& report) {
  return static_cast<std::size_t>(std::count_if(
      report.pending.begin(), report.pending.end(), [](const LeftFile& file) {
        return !file.passing;
      }));
}

std::optional<Trouble> Explain(const std::filesystem::path& root,
                               const AutoStatus& status,
                               std::chrono::system_clock::time_point now) {
  Trouble trouble;
  const auto safe = Tr("Your notes are safe on this device.");
  if (status.state == AutoState::kFailed) {
    trouble.last = Last(root, status, now);
    trouble.button = Tr("Try Again");
    if (status.outdated) {
      trouble.title = Tr("Mandu'a needs your passphrase");
      trouble.text = {Tr("It was updated, and asks for it once. Until then "
                         "nothing is sent or received."),
                      safe};
      trouble.button = Tr("Enter Passphrase");
      trouble.action = Trouble::Action::kConnect;
    } else if (status.refused) {
      trouble.title = Tr("This device is not connected");
      trouble.text = {
          Tr("Your notes are safe here, but the other devices do "
             "not get them.")};
      trouble.button = Tr("Connect Again");
      trouble.action = Trouble::Action::kConnect;
    } else if (status.unreachable && OnlyAtHome(root)) {
      trouble.title = Tr("Not at home");
      trouble.text = {Tr("Your notes will synchronize at home, as you chose. "
                         "If you are there, your always-on device may be off."),
                      safe + ' ' + Waiting(root, true)};
    } else if (status.unreachable) {
      trouble.title = Tr("Not connected");
      trouble.text = {Tr("Your always-on device does not answer. It may be "
                         "off, or you may be away from its network."),
                      safe + ' ' + Waiting(root, true)};
    } else {
      trouble.title = Tr("It could not synchronize");
      trouble.text = {status.error, safe + ' ' + Waiting(root, false)};
    }
    return trouble;
  }
  const auto count = CountTrouble(status.report);
  if (status.state != AutoState::kIdle || count == 0) return std::nullopt;
  trouble.title = Attention(count);
  for (const auto& file : status.report.pending) {
    if (file.passing) continue;
    trouble.files.push_back(file);
    trouble.files.back().path = Name(file.path);
  }
  trouble.text = {Tr("Everything else is up to date.")};
  trouble.last = Last(root, status, now);
  trouble.button = Tr("Try Again");
  return trouble;
}

std::string StatusLabel(const AutoStatus& status, bool automatic,
                        std::chrono::system_clock::time_point now) {
  switch (status.state) {
    case AutoState::kOff:
      return status.finished ? Tr("Only on this computer") : "";
    case AutoState::kSyncing:
      return Tr("Syncing…");
    case AutoState::kFailed:
      // Trying again is of no use: somebody has to do something.
      if (status.outdated) return Tr("Enter your passphrase");
      if (status.refused) return Tr("Connect again");
      if (status.unsent) return Tr("Changes to send");
      return status.unreachable ? Tr("Not connected") : Tr("Sync error");
    case AutoState::kIdle:
      break;
  }
  if (const auto files = CountTrouble(status.report); files > 0) {
    return Attention(files);
  }
  if (status.unsent) return Tr("Changes to send");
  if (!automatic) return Tr("Auto sync off");
  return status.synced_at ? Ago(now - *status.synced_at) : Tr("Up to date");
}

std::optional<Taken> TakenAway(const std::vector<Removal>& removals,
                               const std::vector<std::string>& closed) {
  Taken taken;
  const Removal* last = nullptr;
  for (const auto& removal : removals) {
    if (std::none_of(closed.begin(), closed.end(), [&](const auto& id) {
          return removal.path == id + ".md";
        })) {
      continue;
    }
    last = &removal;
    taken.deletions.push_back(removal.deletion);
  }
  if (last == nullptr) return std::nullopt;
  if (taken.deletions.size() > 1) {
    taken.text =
        Tr("{0} open notes were deleted on another device. They are "
           "in the trash",
           taken.deletions.size());
  } else if (last->by.empty()) {
    taken.text = Tr("{0} was deleted on another device. It is in the trash",
                    Name(last->path));
  } else {
    taken.text = Tr("{0} was deleted on {1}. It is in the trash",
                    Name(last->path), last->by);
  }
  return taken;
}

SyncMessage SyncNews::Read(const AutoStatus& status) {
  SyncMessage message;
  if (!status.finished) return message;
  message.removals = status.report.removals;
  const Report& report = status.report;
  if (status.state == AutoState::kFailed) {
    // Retries stay quiet unless somebody is waiting for the answer.
    if (!failed_ || asked_) {
      message.text = status.refused ? Tr("This device is not connected")
                                    : Tr("Sync failed: {0}", status.error);
    }
    message.warning = true;
    failed_ = true;
    asked_ = false;
  } else if (status.state == AutoState::kIdle) {
    const bool back = std::exchange(failed_, false);
    Add(message.text, Mark("Received {0}"), Mark(", received {0}"),
        report.downloaded);
    Add(message.text, Mark("Merged {0}"), Mark(", merged {0}"), report.merged);
    Add(message.text, Mark("Removed {0}"), Mark(", removed {0}"),
        report.trashed);
    const auto trouble = CountTrouble(report);
    if (trouble > 0 && (asked_ || trouble != trouble_)) {
      if (!message.text.empty()) message.text += ". ";
      message.text += Attention(trouble);
      message.warning = true;
    }
    trouble_ = trouble;
    if (message.text.empty() && asked_ && report.conflicts.empty()) {
      message.text = report.uploaded.empty()
                         ? Tr("Everything is up to date")
                         : Tr("Up to date, {0} sent", report.uploaded.size());
    }
    // Replaces the failure still on screen.
    if (message.text.empty() && back) message.text = Tr("Up to date again");
    asked_ = false;
    if (report.conflicts.size() == 1) {
      message.notice = Tr("Edited on two devices: your version is in {0}",
                          Name(report.conflicts[0]));
    } else if (!report.conflicts.empty()) {
      message.notice =
          Tr("{0} files were edited on two devices: your versions end in "
             "-conflict",
             report.conflicts.size());
    }
  }
  return message;
}

}  // namespace mandua::sync
