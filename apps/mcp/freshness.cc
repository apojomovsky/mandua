#include "mcp/freshness.h"

namespace mandua::mcp {

Freshness::Freshness(bool expected, std::chrono::milliseconds patience)
    : expected_(expected),
      deadline_(std::chrono::steady_clock::now() + patience) {}

void Freshness::Told(const sync::AutoStatus& status) {
  const std::lock_guard lock(mutex_);
  progress_ = status.progress;
  // Still synchronizing at the end: another program was at it.
  if (!status.finished || status.state == sync::AutoState::kSyncing) return;
  outcome_ = status;
  settled_.notify_all();
}

std::string Freshness::Warning() {
  if (!expected_) return {};
  std::unique_lock lock(mutex_);
  settled_.wait_until(lock, deadline_, [this] {
    return outcome_.has_value();
  });
  if (!outcome_) {
    std::string text = "The notes are still being synchronized";
    if (progress_) {
      text += " (" + std::to_string(progress_->done) + " of " +
              std::to_string(progress_->total) + " files)";
    }
    return text + ", so some may be missing or old.";
  }
  if (outcome_->state != sync::AutoState::kFailed) return {};
  return "The last synchronization failed, so notes may be missing or old: " +
         outcome_->error +
         ". Changes are kept here and sent once it works again.";
}

}  // namespace mandua::mcp
