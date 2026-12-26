#include "mandua/sync/status.h"

#include <utility>
#include <vector>

namespace mandua::sync {
namespace {

using Paths = std::vector<std::string>;

std::string Name(const std::string& path) {
  auto name = path.substr(path.find_last_of('/') + 1);
  if (name.ends_with(".md")) name.resize(name.size() - 3);
  return name;
}

// Names one file, or counts several.
void Add(std::string& text, const std::string& what, const Paths& paths) {
  if (paths.empty()) return;
  if (!text.empty()) text += ", ";
  // Only the first word starts with a capital.
  text += text.empty()
              ? what
              : std::string(1, static_cast<char>(what[0] - 'A' + 'a')) +
                    what.substr(1);
  text += ' ' + (paths.size() == 1 ? Name(paths[0])
                                   : std::to_string(paths.size()) + " files");
}

std::string Ago(std::chrono::system_clock::duration passed) {
  using std::chrono::duration_cast;
  const auto seconds = duration_cast<std::chrono::seconds>(passed).count();
  if (seconds < 10) return "just now";
  if (seconds < 60) return std::to_string(seconds / 10 * 10) + " s ago";
  if (seconds < 3600) return std::to_string(seconds / 60) + " min ago";
  return std::to_string(seconds / 3600) + " h ago";
}

}  // namespace

std::string StatusLabel(const AutoStatus& status, bool automatic,
                        std::chrono::system_clock::time_point now) {
  switch (status.state) {
    case AutoState::kOff:
      return status.finished ? "On this computer only" : "";
    case AutoState::kSyncing:
      return "Syncing…";
    case AutoState::kFailed:
      return std::string(status.unreachable ? "Offline" : "Sync error") +
             (status.unsent ? ", changes to send" : "");
    case AutoState::kIdle:
      break;
  }
  if (status.unsent) return "Changes to send";
  if (!automatic) return "Auto sync off";
  std::string text = "Synced";
  if (status.synced_at) text += " " + Ago(now - *status.synced_at);
  if (const auto left = status.report.pending.size(); left > 0) {
    text += ", " + std::to_string(left) + " left for later";
  }
  return text;
}

SyncMessage SyncNews::Read(const AutoStatus& status) {
  SyncMessage message;
  if (!status.finished) return message;
  const Report& report = status.report;
  if (status.state == AutoState::kFailed) {
    // Retries stay quiet unless somebody is waiting for the answer.
    if (!failed_ || asked_) message.text = "Sync failed: " + status.error;
    message.warning = true;
    failed_ = true;
    asked_ = false;
  } else if (status.state == AutoState::kIdle) {
    const bool back = std::exchange(failed_, false);
    Add(message.text, "Received", report.downloaded);
    Add(message.text, "Merged", report.merged);
    Add(message.text, "Removed", report.trashed);
    if (message.text.empty() && asked_ && report.conflicts.empty()) {
      message.text = "Synced, " + std::to_string(report.uploaded.size()) +
                     " sent and nothing new";
    }
    // Replaces the failure still on screen.
    if (message.text.empty() && back) message.text = "Synced again";
    asked_ = false;
    if (report.conflicts.size() == 1) {
      message.notice = "Edited on two devices: your version is in " +
                       Name(report.conflicts[0]) + " (Esc to dismiss)";
    } else if (!report.conflicts.empty()) {
      message.notice = std::to_string(report.conflicts.size()) +
                       " files were edited on two devices: your versions end "
                       "in -conflict (Esc to dismiss)";
    }
  }
  return message;
}

}  // namespace mandua::sync
