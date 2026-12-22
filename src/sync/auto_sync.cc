#include "mandua/sync/auto_sync.h"

#include <algorithm>
#include <memory>
#include <utility>

#include "mandua/sync/http.h"

namespace mandua::sync {
namespace {

// The connection of the run in progress, so that it can be cancelled.
struct Connection {
  std::mutex mutex;
  std::unique_ptr<Remote> remote;
  bool cancelled = false;
};

}  // namespace

Job DeviceJob(const std::filesystem::path& root) {
  auto connection = std::make_shared<Connection>();
  return {[root] {
            try {
              return LoadConfig(root).has_value();
            } catch (const std::exception&) {
              // Let the run fail and report why.
              return true;
            }
          },
          [root, connection] {
            const auto config = LoadConfig(root);
            if (!config)
              throw std::runtime_error("Synchronization is not set up");
            auto remote =
                ConnectHttp(config->url, config->token, config->allow_http);
            Remote* using_now = remote.get();
            {
              const std::lock_guard lock(connection->mutex);
              if (connection->cancelled) {
                throw std::runtime_error("Synchronization was cancelled");
              }
              connection->remote = std::move(remote);
            }
            return Synchronize(root, *using_now, config->key);
          },
          [connection] {
            const std::lock_guard lock(connection->mutex);
            connection->cancelled = true;
            if (connection->remote) connection->remote->Cancel();
          }};
}

bool ChangedLocalFiles(const Report& report) {
  return !report.downloaded.empty() || !report.trashed.empty() ||
         !report.merged.empty() || !report.conflicts.empty();
}

AutoSync::AutoSync(Job job, Listener listener, bool enabled, Timing timing)
    : job_(std::move(job)),
      listener_(std::move(listener)),
      timing_(timing),
      due_(Clock::now()),
      latest_(Clock::time_point::max()),
      enabled_(enabled),
      worker_([this] {
        Loop();
      }) {}

AutoSync::~AutoSync() {
  {
    std::unique_lock lock(mutex_);
    stopping_ = true;
    wake_.notify_all();
    if (!done_.wait_for(lock, timing_.grace,
                        [this] {
                          return finished_;
                        }) &&
        job_.cancel) {
      lock.unlock();
      job_.cancel();
    }
  }
  worker_.join();
}

void AutoSync::Changed() {
  const std::lock_guard lock(mutex_);
  const auto now = Clock::now();
  // Changes that never pause are still sent now and then.
  if (!changed_) latest_ = now + 10 * timing_.settle;
  changed_ = true;
  due_ = std::min(now + timing_.settle, latest_);
  wake_.notify_all();
}

void AutoSync::Request() {
  const std::lock_guard lock(mutex_);
  requested_ = true;
  wake_.notify_all();
}

std::optional<Report> AutoSync::Run() {
  std::unique_lock lock(mutex_);
  // A run already in progress may have looked before the latest change.
  const std::uint64_t wanted = started_ + 1;
  requested_ = true;
  wake_.notify_all();
  done_.wait(lock, [&] {
    return completed_ >= wanted || finished_;
  });
  if (failure_) std::rethrow_exception(failure_);
  return report_;
}

void AutoSync::SetEnabled(bool enabled) {
  const std::lock_guard lock(mutex_);
  if (enabled && !enabled_) due_ = Clock::now();
  enabled_ = enabled;
  wake_.notify_all();
}

void AutoSync::Loop() {
  std::unique_lock lock(mutex_);
  while (true) {
    const bool unsent = enabled_ && changed_;
    if (stopping_ && !unsent && !requested_) break;
    if (stopping_ || requested_ || (enabled_ && Clock::now() >= due_)) {
      RunOnce(lock);
      // One last attempt is enough.
      if (stopping_) break;
    } else if (enabled_) {
      // Copied, as waiting releases the lock that protects `due_`.
      const auto until = due_;
      wake_.wait_until(lock, until);
    } else {
      wake_.wait(lock);
    }
  }
  finished_ = true;
  done_.notify_all();
}

void AutoSync::RunOnce(std::unique_lock<std::mutex>& lock) {
  requested_ = false;
  changed_ = false;
  const std::uint64_t number = ++started_;
  lock.unlock();

  const auto tell = [this](AutoStatus status) {
    if (listener_) listener_(status);
  };
  AutoStatus status;
  std::optional<Report> report;
  std::exception_ptr failure;
  bool busy = false;
  try {
    if (job_.ready()) {
      tell({AutoState::kSyncing, {}, {}});
      report = job_.run();
      status = {AutoState::kIdle, {}, *report};
    }
  } catch (const Busy&) {
    busy = true;
    failure = std::current_exception();
    // Another interface is at it; this one has not synchronized yet.
    status.state = AutoState::kSyncing;
  } catch (const std::exception& error) {
    failure = std::current_exception();
    status = {AutoState::kFailed,
              error.what(),
              {},
              dynamic_cast<const Unreachable*>(&error) != nullptr};
  }
  tell(status);

  lock.lock();
  completed_ = number;
  report_ = std::move(report);
  failure_ = failure;
  if (busy) changed_ = true;
  due_ = Clock::now() + (changed_ ? timing_.settle : timing_.interval);
  if (busy) latest_ = due_;
  done_.notify_all();
}

}  // namespace mandua::sync
