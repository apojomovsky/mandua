#pragma once

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <thread>

#include "mandua/sync/sync.h"

namespace mandua::sync {

/** @brief The work an AutoSync repeats. */
struct Job {
  /** @brief Tells whether there is anything to synchronize with. */
  std::function<bool()> ready;
  /** @brief Synchronizes once, telling its progress; throws on failure. */
  std::function<Report(const ProgressListener&)> run;
  /** @brief Makes a running `run` fail soon; called from another thread. */
  std::function<void()> cancel;
};

/** @brief Synchronizes a notes directory with the server it was set up with.
 * @param root Notes directory.
 * @return Job reading the device configuration at every run.
 */
[[nodiscard]] Job DeviceJob(const std::filesystem::path& root);

/** @brief What the synchronization is doing. */
enum class AutoState {
  /** @brief Never set up. */
  kOff,
  /** @brief The last run succeeded. */
  kIdle,
  /** @brief Running. */
  kSyncing,
  /** @brief The last run failed; it will be retried. */
  kFailed,
};

/** @brief Progress told to the interface. */
struct AutoStatus {
  /** @brief Current state. */
  AutoState state = AutoState::kOff;
  /** @brief Why it failed, when it did. */
  std::string error;
  /** @brief What the run that just finished did. */
  Report report;
  /** @brief Whether it failed because no answer came from the server. */
  bool unreachable = false;
  /** @brief How far a run is, once it takes a while. */
  std::optional<Progress> progress = {};
};

/** @brief Describes a state in a line, for somebody waiting for it.
 * @param status State to describe.
 * @return Progress, result or reason of the failure.
 */
[[nodiscard]] std::string Describe(const AutoStatus& status);

/** @brief Tells whether a run changed local files.
 * @param report Outcome of a run.
 * @return True if the interface should reload.
 */
[[nodiscard]] bool ChangedLocalFiles(const Report& report);

/** @brief How long an AutoSync waits. */
struct Timing {
  /** @brief Quiet time after a change before sending it. */
  std::chrono::milliseconds settle{3000};
  /** @brief Time between runs that look for remote changes. */
  std::chrono::milliseconds interval{60000};
  /** @brief Longest wait for the last run when closing. */
  std::chrono::milliseconds grace{5000};
};

/** @brief Runs a Job in the background when it is worth it. */
class AutoSync {
 public:
  /** @brief Receives progress, on the background thread. */
  using Listener = std::function<void(const AutoStatus&)>;

  /** @brief Starts, running at once if enabled.
   * @param job What to run.
   * @param listener Told about progress; may be empty.
   * @param enabled Whether to run without being asked.
   * @param timing Waits.
   */
  AutoSync(Job job, Listener listener, bool enabled = true, Timing timing = {});

  /** @brief Sends a pending change, cancelling if it takes too long. */
  ~AutoSync();

  AutoSync(const AutoSync&) = delete;
  AutoSync& operator=(const AutoSync&) = delete;

  /** @brief Notes that local files changed. */
  void Changed();

  /** @brief Asks for a run without waiting for it. */
  void Request();

  /** @brief Runs and waits.
   * @return What it did, or an empty optional if never set up.
   * @throws std::runtime_error if the run fails.
   */
  std::optional<Report> Run();

  /** @brief Turns runs that nobody asked for on or off.
   * @param enabled New value.
   */
  void SetEnabled(bool enabled);

 private:
  /** @brief Clock used for scheduling. */
  using Clock = std::chrono::steady_clock;

  void Loop();
  void RunOnce(std::unique_lock<std::mutex>& lock);

  const Job job_;
  const Listener listener_;
  const Timing timing_;
  std::mutex mutex_;
  std::condition_variable wake_;
  std::condition_variable done_;
  Clock::time_point due_;
  Clock::time_point latest_;
  bool enabled_;
  bool requested_ = false;
  bool changed_ = false;
  bool stopping_ = false;
  bool finished_ = false;
  std::uint64_t started_ = 0;
  std::uint64_t completed_ = 0;
  std::optional<Report> report_;
  std::exception_ptr failure_;
  std::thread worker_;
};

}  // namespace mandua::sync
