#pragma once

#include <chrono>
#include <condition_variable>
#include <mutex>
#include <optional>
#include <string>

#include "mandua/sync/auto_sync.h"

namespace mandua::mcp {

/** @brief Knows whether the notes are what the server has.
 *
 * Told from one thread and asked from another.
 */
class Freshness {
 public:
  /** @brief Starts counting the time.
   * @param expected Whether notes are synchronized without being asked.
   * @param patience Longest wait for the first synchronization.
   */
  Freshness(bool expected, std::chrono::milliseconds patience);

  /** @brief Takes the progress of the synchronization.
   * @param status Progress, as AutoSync tells it.
   */
  void Told(const sync::AutoStatus& status);

  /** @brief Waits for the first synchronization, while there is time.
   * @return What an agent should know about the notes; empty if they are fresh.
   */
  [[nodiscard]] std::string Warning();

 private:
  const bool expected_;
  const std::chrono::steady_clock::time_point deadline_;
  std::mutex mutex_;
  std::condition_variable settled_;
  // How the last run that reached an end went.
  std::optional<sync::AutoStatus> outcome_;
  std::optional<sync::Progress> progress_;
};

}  // namespace mandua::mcp
