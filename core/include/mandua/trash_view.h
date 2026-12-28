#pragma once

#include <chrono>
#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "mandua/dates.h"
#include "mandua/trash.h"
#include "mandua/workspace.h"

namespace mandua {

/** @brief A line of the trash as apps show it. */
struct TrashRow {
  /** @brief What it stands for. */
  enum class Kind { kHeading, kNote, kList, kFolder, kPicture, kFile };

  /** @brief What it stands for. */
  Kind kind = Kind::kHeading;
  /** @brief Its name, or the text of a heading. */
  std::string title;
  /** @brief The folder it was in; empty for none, and in headings. */
  std::string place;
  /** @brief When it was deleted, in few letters; empty if not known. */
  std::string when;
  /** @brief The deletion; empty in headings. */
  Trashed thing;
};

/** @brief Arranges the trash by when things were deleted.
 * @param things What is in the trash, the latest first.
 * @param now The present, on this device.
 * @param query What names and places must have; empty for all.
 * @return Headings and what is under each.
 */
[[nodiscard]] std::vector<TrashRow> TrashRows(
    const std::vector<Trashed>& things, const Moment& now,
    std::string_view query = {});

/** @brief Tells what time of this device an instant was.
 * @param when The instant.
 * @return Its day and time here.
 */
[[nodiscard]] Moment LocalTime(std::chrono::sys_seconds when);

/** @brief Tells where something was and when it was deleted.
 * @param row Its row.
 * @return Short sentences, each to be shown apart from the others.
 */
[[nodiscard]] std::vector<std::string> AboutTrashed(const TrashRow& row);

/** @brief Reads what something in the trash has, to look at it.
 * @param root Notes directory.
 * @param row Its row.
 * @return Markdown: the note itself, what a folder holds, or the picture as a
 * link that only means something with PathInTrash().
 */
[[nodiscard]] std::string ReadTrashed(const std::filesystem::path& root,
                                      const TrashRow& row);

/** @brief Gets where a file or folder of the trash is on the disk.
 * @param root Notes directory.
 * @param thing The deletion.
 * @return Path inside the hidden folder of the trash.
 */
[[nodiscard]] std::filesystem::path PathInTrash(
    const std::filesystem::path& root, const Trashed& thing);

/** @brief Writes a text so that Markdown shows it as it is.
 * @param text Any text of one line.
 * @return Markdown.
 */
[[nodiscard]] std::string Literal(std::string_view text);

/** @brief Tells what came of restoring something.
 * @param thing What was restored.
 * @param restored Where it is now; nothing if it was no longer there.
 * @return Text for the user.
 */
[[nodiscard]] std::string AboutRestored(
    const Trashed& thing, const std::optional<Restored>& restored);

/** @brief Tells how many things there are, as in "3 things".
 * @param count How many.
 * @return Text for the user.
 */
[[nodiscard]] std::string ThingCount(std::size_t count);

}  // namespace mandua
