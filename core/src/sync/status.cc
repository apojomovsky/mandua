#include "mandua/sync/status.h"

#include <utility>
#include <vector>

#include "mandua/language.h"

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

}  // namespace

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
      if (status.refused) return Tr("Connect this device again");
      if (status.unsent) {
        return status.unreachable ? Tr("Not reachable now, changes to send")
                                  : Tr("Sync error, changes to send");
      }
      return status.unreachable ? Tr("Not reachable now") : Tr("Sync error");
    case AutoState::kIdle:
      break;
  }
  if (status.unsent) return Tr("Changes to send");
  if (!automatic) return Tr("Auto sync off");
  std::string text =
      status.synced_at ? Ago(now - *status.synced_at) : Tr("Up to date");
  if (const auto left = status.report.pending.size(); left > 0) {
    text += Tr(", {0} left for later", left);
  }
  return text;
}

SyncMessage SyncNews::Read(const AutoStatus& status) {
  SyncMessage message;
  if (!status.finished) return message;
  const Report& report = status.report;
  if (status.state == AutoState::kFailed) {
    // Retries stay quiet unless somebody is waiting for the answer.
    if (!failed_ || asked_) {
      message.text =
          status.refused ? status.error : Tr("Sync failed: {0}", status.error);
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
    if (message.text.empty() && asked_ && report.conflicts.empty()) {
      message.text = report.uploaded.empty()
                         ? Tr("Everything is up to date")
                         : Tr("Up to date, {0} sent", report.uploaded.size());
    }
    // Replaces the failure still on screen.
    if (message.text.empty() && back) message.text = Tr("Up to date again");
    asked_ = false;
    if (report.conflicts.size() == 1) {
      message.notice =
          Tr("Edited on two devices: your version is in {0} (Esc to dismiss)",
             Name(report.conflicts[0]));
    } else if (!report.conflicts.empty()) {
      message.notice =
          Tr("{0} files were edited on two devices: your versions end in "
             "-conflict (Esc to dismiss)",
             report.conflicts.size());
    }
  }
  return message;
}

}  // namespace mandua::sync
