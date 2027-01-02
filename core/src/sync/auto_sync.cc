#include "mandua/sync/auto_sync.h"

#include <algorithm>
#include <memory>
#include <utility>

#include "mandua/language.h"
#include "mandua/sync/home_server.h"
#include "mandua/sync/http.h"

namespace mandua::sync {
namespace {

constexpr auto kProgressPause = std::chrono::milliseconds(100);

// The connection of the run in progress, so that it can be cancelled.
struct Connection {
  std::mutex mutex;
  std::unique_ptr<Remote> remote;
  bool cancelled = false;
};

// Replaces the connection, unless it was cancelled meanwhile.
Remote& Use(Connection& connection, std::unique_ptr<Remote> remote) {
  const std::lock_guard lock(connection.mutex);
  if (connection.cancelled) {
    throw std::runtime_error(Tr("Synchronization was cancelled"));
  }
  connection.remote = std::move(remote);
  return *connection.remote;
}

}  // namespace

Job DeviceJob(const std::filesystem::path& root) {
  auto connection = std::make_shared<Connection>();
  auto waiting = std::make_shared<Connection>();
  // Only used by the runs, one at a time.
  auto served = std::make_shared<std::unique_ptr<HomeServer>>();
  return {[root, served] {
            try {
              if (LoadConfig(root)) return true;
              // It was disconnected.
              served->reset();
              return false;
            } catch (const std::exception&) {
              // Let the run fail and report why.
              return true;
            }
          },
          [root, connection, served](const ProgressListener& progress) {
            const auto config = LoadConfig(root);
            if (!config)
              throw std::runtime_error(Tr("Synchronization is not set up"));
            // The folder may have gone to another.
            if (*served && !(*served)->Serves(config->server)) served->reset();
            // Another program may have been doing it until now.
            if (!*served) *served = HomeServer::Resume(root);
            return Synchronize(root, Use(*connection, Connect(config->server)),
                               config->key, progress);
          },
          [connection] {
            const std::lock_guard lock(connection->mutex);
            connection->cancelled = true;
            if (connection->remote) connection->remote->Cancel();
          },
          [root, waiting](std::int64_t since) -> std::optional<std::int64_t> {
            const auto config = LoadConfig(root);
            if (!config) return std::nullopt;
            return Use(*waiting, Connect(config->server)).WaitForChange(since);
          },
          [waiting] {
            const std::lock_guard lock(waiting->mutex);
            waiting->cancelled = true;
            if (waiting->remote) waiting->remote->Cancel();
          }};
}

std::string Describe(const AutoStatus& status) {
  const auto count = [](std::size_t files) {
    return Trn(files, "{0} file", "{0} files");
  };
  const Report& report = status.report;
  if (status.refused) return status.error;
  if (status.state == AutoState::kFailed) {
    return Tr("Sync failed: {0}. It will be tried again.", status.error);
  }
  if (status.state != AutoState::kIdle) {
    if (!status.progress) return Tr("Contacting your device…");
    return Tr(status.progress->sending ? Mark("Sending {0} of {1}…")
                                       : Mark("Receiving {0} of {1}…"),
              status.progress->done, count(status.progress->total));
  }
  std::string text =
      Tr("Synchronized: {0} received, {1} sent.",
         count(report.downloaded.size()), report.uploaded.size());
  if (!report.conflicts.empty()) {
    text += ' ' + Tr("Both versions were kept of {0} that differed.",
                     count(report.conflicts.size()));
  }
  for (const auto& file : report.pending) text += '\n' + InALine(file);
  return text;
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
      }) {
  if (!job_.wait) return;
  watched_ = false;
  watcher_ = std::thread([this] {
    WatchUntilStopped();
  });
}

AutoSync::~AutoSync() {
  {
    std::unique_lock lock(mutex_);
    stopping_ = true;
    wake_.notify_all();
    watch_.notify_all();
    if (job_.stop_waiting) {
      lock.unlock();
      job_.stop_waiting();
      lock.lock();
    }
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
  if (!watcher_.joinable()) return;
  {
    std::unique_lock lock(mutex_);
    // A request that was just about to start would miss being stopped.
    while (!done_.wait_for(lock, std::chrono::milliseconds(50), [this] {
      return watched_;
    })) {
      if (!job_.stop_waiting) continue;
      lock.unlock();
      job_.stop_waiting();
      lock.lock();
    }
  }
  watcher_.join();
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
  watch_.notify_all();
}

void AutoSync::Loop() {
  std::unique_lock lock(mutex_);
  while (true) {
    const bool unsent = enabled_ && changed_;
    if (stopping_ && !unsent && !requested_) break;
    if (stopping_ || requested_ || (enabled_ && Clock::now() >= due_)) {
      // One that began before may have missed the latest change.
      const bool last = stopping_;
      RunOnce(lock);
      if (last) break;
    } else if (changed_ && !told_) {
      told_ = true;
      if (status_.state == AutoState::kOff) continue;
      status_.unsent = true;
      status_.finished = false;
      // Told already.
      auto left = std::move(status_.report.pending);
      status_.report = {};
      status_.report.pending = std::move(left);
      lock.unlock();
      if (listener_) listener_(status_);
      lock.lock();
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

void AutoSync::WatchUntilStopped() {
  Watch();
  const std::lock_guard lock(mutex_);
  watched_ = true;
  done_.notify_all();
}

void AutoSync::Watch() {
  std::unique_lock lock(mutex_);
  auto pause = timing_.retry;
  while (!stopping_) {
    if (!enabled_ || !contacted_) {
      watch_.wait(lock);
    } else if (WatchOnce(lock)) {
      pause = timing_.retry;
    } else {
      watch_.wait_for(lock, pause, [this] {
        return stopping_;
      });
      pause = std::min(2 * pause, timing_.interval);
    }
  }
}

// Returns whether the server can be asked again right away.
bool AutoSync::WatchOnce(std::unique_lock<std::mutex>& lock) {
  const std::int64_t since = cursor_;
  std::optional<std::int64_t> latest;
  bool answered = true;
  lock.unlock();
  try {
    latest = job_.wait(since);
  } catch (const std::exception&) {
    answered = false;
  }
  lock.lock();
  // What is being sent now would look like news from elsewhere.
  watch_.wait(lock, [this] {
    return stopping_ || !running_;
  });
  if (stopping_ || !enabled_) return true;
  // The server cannot tell.
  if (answered && !latest) return false;
  const bool failed = failure_ != nullptr;
  // Also to show that the server went away, or is back.
  if (answered == failed || (answered && *latest > cursor_)) {
    const std::uint64_t before = completed_;
    due_ = Clock::now();
    wake_.notify_all();
    watch_.wait(lock, [&] {
      return stopping_ || !enabled_ || completed_ != before;
    });
  }
  return answered && failure_ == nullptr;
}

void AutoSync::RunOnce(std::unique_lock<std::mutex>& lock) {
  const bool sending = changed_ || unsent_;
  requested_ = false;
  changed_ = false;
  told_ = false;
  running_ = true;
  const std::uint64_t number = ++started_;
  lock.unlock();

  const auto tell = [this](AutoStatus status) {
    if (listener_) listener_(status);
  };
  AutoStatus syncing;
  syncing.state = AutoState::kSyncing;
  syncing.unsent = sending;
  syncing.synced_at = status_.synced_at;
  AutoStatus status;
  std::optional<Report> report;
  std::exception_ptr failure;
  bool busy = false;
  try {
    if (job_.ready()) {
      tell(syncing);
      auto told = Clock::now();
      report = job_.run([&](const Progress& progress) {
        // Often enough to look alive, whatever the number of files.
        if (Clock::now() - told < kProgressPause) return;
        told = Clock::now();
        syncing.progress = progress;
        tell(syncing);
      });
      status = {AutoState::kIdle, {}, *report};
      status_.synced_at = std::chrono::system_clock::now();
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
              dynamic_cast<const Unreachable*>(&error) != nullptr,
              dynamic_cast<const Refused*>(&error) != nullptr ||
                  dynamic_cast<const Stranger*>(&error) != nullptr,
              dynamic_cast<const Outdated*>(&error) != nullptr};
  }
  status.unsent = failure != nullptr && sending;
  status.finished = true;
  status.synced_at = status_.synced_at;
  tell(status);
  status_ = std::move(status);

  lock.lock();
  running_ = false;
  unsent_ = failure != nullptr && sending;
  contacted_ = contacted_ || report || failure;
  if (report) cursor_ = report->cursor;
  completed_ = number;
  report_ = std::move(report);
  failure_ = failure;
  if (busy) changed_ = true;
  due_ = Clock::now() + (changed_ ? timing_.settle : timing_.interval);
  if (busy) latest_ = due_;
  done_.notify_all();
  watch_.notify_all();
}

}  // namespace mandua::sync
