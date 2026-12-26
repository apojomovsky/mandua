#pragma once

#include <chrono>
#include <string>

#include "mandua/sync/auto_sync.h"

namespace mandua::sync {

/** @brief Puts how the synchronization is in a few words, for a status bar.
 * @param status Latest status.
 * @param automatic Whether it runs without being asked.
 * @param now Current time, to tell how long ago it was.
 * @return Text such as `Synced 20 s ago`; empty if nothing is known yet.
 * A finished run that found no server means that there is none.
 */
[[nodiscard]] std::string StatusLabel(
    const AutoStatus& status, bool automatic,
    std::chrono::system_clock::time_point now);

/** @brief Something to tell the user about a run. */
struct SyncMessage {
  /** @brief What happened; may be empty. */
  std::string text;
  /** @brief Whether that is a problem. */
  bool warning = false;
  /** @brief What to keep on screen until the user has seen it; may be empty. */
  std::string notice;
};

/** @brief Decides what is worth telling, so that every interface says the same.
 */
class SyncNews {
 public:
  /** @brief Notes that the user asked for a run and awaits an answer. */
  void Ask() { asked_ = true; }

  /** @brief Reads a status.
   * @param status Status just received.
   * @return What to tell; empty for most, as failures are told only once.
   */
  [[nodiscard]] SyncMessage Read(const AutoStatus& status);

 private:
  bool asked_ = false;
  bool failed_ = false;
};

}  // namespace mandua::sync
