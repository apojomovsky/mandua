#pragma once

#include <cstddef>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include "mandua/dates.h"

namespace mandua {

/** @brief Fewest days that things can stay in the trash. It is also how long
 * they are shown as about to be erased. */
inline constexpr int kFewestTrashDays = 7;

/** @brief Most days that can be chosen. */
inline constexpr int kMostTrashDays = 3650;

/** @brief Tells how long things stay in the trash.
 * @param root Notes directory.
 * @return Days, or an empty optional if nothing is erased by itself, which is
 * also so when what was chosen cannot be read.
 */
[[nodiscard]] std::optional<int> TrashDays(const std::filesystem::path& root);

/** @brief Chooses how long things stay in the trash.
 *
 * Erases nothing, and forgets when each thing was to be erased. Like
 * CheckTrash(), it is called holding FilesMutex().
 * @param root Notes directory.
 * @param days From kFewestTrashDays to kMostTrashDays; empty for ever.
 * @throws std::invalid_argument if the days are too few or too many.
 * @throws std::runtime_error if it cannot be kept.
 */
void SetTrashDays(const std::filesystem::path& root, std::optional<int> days);

/** @brief Erases what stayed long enough, and marks what will soon have.
 *
 * Something is only erased if an earlier check marked it, at least
 * kFewestTrashDays before.
 * @param root Notes directory.
 * @param today The present day on this device.
 * @return How many things were erased.
 */
std::size_t CheckTrash(const std::filesystem::path& root, Day today);

/** @brief Checks the trash once a day while an app is open, on a thread of its
 * own. */
class DailyTrashCheck {
 public:
  /** @brief Checks nothing yet.
   * @param root Notes directory.
   */
  explicit DailyTrashCheck(std::filesystem::path root);

  /** @brief Waits for the check that is running, if any. */
  ~DailyTrashCheck();

  DailyTrashCheck(const DailyTrashCheck&) = delete;
  DailyTrashCheck& operator=(const DailyTrashCheck&) = delete;

  /** @brief Starts a check, unless there was one today. To be called every some
   * seconds, always from the same thread. */
  void Tick();

 private:
  std::filesystem::path root_;
  std::optional<Day> checked_;
  std::thread worker_;
};

/** @brief Tells when the marked things will be erased.
 * @param root Notes directory.
 * @return Days, by the identifier of the deletion.
 */
[[nodiscard]] std::map<std::string, Day> TrashMarks(
    const std::filesystem::path& root);

/** @brief Gets the periods that apps offer, besides any number of days.
 * @return Days, the first one empty for ever.
 */
[[nodiscard]] std::vector<std::optional<int>> UsualTrashDays();

/** @brief Names a period, as something to choose.
 * @param days The days; empty for ever.
 * @return Text for the user.
 */
[[nodiscard]] std::string TrashDaysName(std::optional<int> days);

/** @brief Tells what a period does with the things in the trash.
 * @param days The days; empty for ever.
 * @return A sentence for the user.
 */
[[nodiscard]] std::string AboutTrashDays(std::optional<int> days);

/** @brief Tells what is about to be erased.
 * @param marks What TrashMarks() gives.
 * @return A sentence for the user; empty if nothing is.
 */
[[nodiscard]] std::string AboutTrashMarks(
    const std::map<std::string, Day>& marks);

}  // namespace mandua
