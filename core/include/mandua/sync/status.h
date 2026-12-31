#pragma once

#include <chrono>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "mandua/sync/auto_sync.h"

namespace mandua::sync {

/** @brief Puts how the synchronization is in a few words, for a status bar.
 * @param status Latest status.
 * @param automatic Whether it runs without being asked.
 * @param now Current time, to tell how long ago it was.
 * @return Text such as `Up to date`; empty if nothing is known yet.
 * A finished run that found no server means that there is none.
 */
[[nodiscard]] std::string StatusLabel(
    const AutoStatus& status, bool automatic,
    std::chrono::system_clock::time_point now);

/** @brief Counts the files left out that somebody has to look at.
 * @param report What a run did.
 * @return How many; those that settle by themselves do not count.
 */
[[nodiscard]] std::size_t CountTrouble(const Report& report);

/** @brief What is wrong with the synchronization, for a small panel. */
struct Trouble {
  /** @brief What the button does. */
  enum class Action {
    /** @brief Synchronize now. */
    kTry,
    /** @brief Ask for what is missing to be let in. */
    kConnect,
  };
  /** @brief A few words. */
  std::string title;
  /** @brief What it means for the notes, as paragraphs. */
  std::vector<std::string> text;
  /** @brief Files that were left out; the name without what is not needed. */
  std::vector<LeftFile> files;
  /** @brief When it last went well; may be empty. */
  std::string last;
  /** @brief Name of the button. */
  std::string button;
  /** @brief What the button does. */
  Action action = Action::kTry;
};

/** @brief Tells what is wrong, whether the notes are safe, and what to do.
 *
 * Without anything wrong, asking for the state is better answered by
 * synchronizing.
 * @param root Notes directory, where changes that wait are counted.
 * @param status Latest status.
 * @param now Current time.
 * @return Nothing if all is well.
 */
[[nodiscard]] std::optional<Trouble> Explain(
    const std::filesystem::path& root, const AutoStatus& status,
    std::chrono::system_clock::time_point now);

/** @brief Something to tell the user about a run. */
struct SyncMessage {
  /** @brief What happened; may be empty. */
  std::string text;
  /** @brief Whether that is a problem. */
  bool warning = false;
  /** @brief What to keep on screen until the user has seen it; may be empty. */
  std::string notice;
  /** @brief What other devices deleted, for TakenAway(). */
  std::vector<Removal> removals;
};

/** @brief Notes that were open and another device deleted. */
struct Taken {
  /** @brief What to keep on screen until the user has seen it. */
  std::string text;
  /** @brief Their deletions, to restore them. */
  std::vector<std::string> deletions;
};

/** @brief Tells about notes that closed because another device deleted them.
 * @param removals What was deleted.
 * @param closed Ids of the notes that closed.
 * @return Nothing if none of them was deleted.
 */
[[nodiscard]] std::optional<Taken> TakenAway(
    const std::vector<Removal>& removals,
    const std::vector<std::string>& closed);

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
  std::size_t trouble_ = 0;
};

}  // namespace mandua::sync
