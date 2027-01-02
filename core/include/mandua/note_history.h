#pragma once

#include <chrono>
#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace mandua {

/** @brief A place in a note, which can be found again after some changes. */
struct NotePlace {
  /** @brief Identifier of the note. */
  std::string id;
  /** @brief Number of the line, from 0. */
  std::size_t line = 0;
  /** @brief Bytes of the line before the place. */
  std::size_t column = 0;
  /** @brief What the line says. */
  std::string text;
};

/** @brief Describes a place in a note.
 * @param id Identifier of the note.
 * @param text Text of the note.
 * @param at Byte of the text.
 * @return The place.
 */
[[nodiscard]] NotePlace PlaceIn(std::string id, std::string_view text,
                                std::size_t at);

/** @brief Finds a place again.
 * @param text Text that the note has now.
 * @param place The place.
 * @return Its byte: in the nearest line that says the same, or else where the
 * line with that number begins.
 */
[[nodiscard]] std::size_t FindPlace(std::string_view text,
                                    const NotePlace& place);

/** @brief The places in notes that were left by a jump, to go back to them.
 *
 * A jump shows another note, or another line of the same one that a link or a
 * search leads to. Moving the cursor is none, and neither is closing a note.
 * The app says from where it jumps, and goes where this tells it to.
 */
class NoteHistory {
 public:
  /** @brief Clock measuring how long a note is shown. */
  using Clock = std::chrono::steady_clock;

  /** @brief Most places to go back to. */
  static constexpr std::size_t kMost = 100;

  /** @brief Keeps a place that is left by a jump, and drops those forward.
   * @param from Where the user is.
   * @param glance Whether this goes through a list, where notes that are only
   * passed by do not count.
   * @param now Current time.
   */
  void Leave(NotePlace from, bool glance = false,
             Clock::time_point now = Clock::now());

  /** @brief The same for a jump inside a note, unless it is to the same line.
   * @param from Where the user is.
   * @param to Where it goes.
   * @param glance As in Leave.
   * @param now Current time.
   */
  void LeaveFor(NotePlace from, const NotePlace& to, bool glance = false,
                Clock::time_point now = Clock::now());

  /** @brief Goes back.
   * @param here Where the user is, if in a note; Forward returns there.
   * @param root Notes directory. Notes that are not there are passed over.
   * @return Where to go, or nothing if there is no place before.
   */
  [[nodiscard]] std::optional<NotePlace> Back(
      const std::optional<NotePlace>& here, const std::filesystem::path& root);

  /** @brief Goes forward again, after going back.
   * @param here As in Back.
   * @param root As in Back.
   * @return Where to go, or nothing if there is no place after.
   */
  [[nodiscard]] std::optional<NotePlace> Forward(
      const std::optional<NotePlace>& here, const std::filesystem::path& root);

  /** @brief Follows notes that were renamed or moved.
   * @param moved Previous and new identifiers.
   */
  void Rename(const std::vector<std::pair<std::string, std::string>>& moved);

 private:
  using Places = std::vector<NotePlace>;

  std::optional<NotePlace> Step(Places& from, Places& to,
                                const std::optional<NotePlace>& here,
                                const std::filesystem::path& root);

  // The nearest ones are at the end.
  Places back_;
  Places forward_;
  // When a list showed the note that is open, if it did.
  std::optional<Clock::time_point> glanced_;
};

}  // namespace mandua
