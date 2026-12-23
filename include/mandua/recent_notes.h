#pragma once

#include <chrono>
#include <filesystem>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace mandua {

/** @brief Gets the notes used lately on this device.
 * @param root Notes directory.
 * @return Identifiers, the latest first; some may no longer exist.
 */
[[nodiscard]] std::vector<std::string> RecentNotes(
    const std::filesystem::path& root);

/** @brief Notes that a note was used; failing to is not an error.
 * @param root Notes directory.
 * @param id Note identifier.
 */
void RememberNote(const std::filesystem::path& root, std::string_view id);

/** @brief Keeps the notes used lately after some were renamed.
 * @param root Notes directory.
 * @param renames Gives the new identifier of each note.
 */
void RenameRecentNotes(
    const std::filesystem::path& root,
    const std::function<std::string(const std::string&)>& renames);

/** @brief Tells which notes are used from what an app shows. */
class NoteVisits {
 public:
  /** @brief Clock measuring how long a note is shown. */
  using Clock = std::chrono::steady_clock;

  /** @brief Starts with no note shown.
   * @param root Notes directory.
   */
  explicit NoteVisits(std::filesystem::path root) : root_(std::move(root)) {}

  /** @brief Counts the note still shown, if it was for long enough. */
  ~NoteVisits();

  NoteVisits(const NoteVisits&) = delete;
  NoteVisits& operator=(const NoteVisits&) = delete;

  /** @brief Tells what is shown; may be called when nothing changed.
   * @param id Note identifier, empty for none.
   * @param now Current time.
   */
  void Show(const std::string& id, Clock::time_point now = Clock::now());

  /** @brief Counts the note being shown, however short that was. */
  void Keep();

 private:
  std::filesystem::path root_;
  std::string shown_;
  Clock::time_point since_;
};

}  // namespace mandua
