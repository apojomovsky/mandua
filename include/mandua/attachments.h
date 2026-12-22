#pragma once

#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace mandua {

/** @brief Largest file that can be attached, and still synchronized. */
inline constexpr std::size_t kMaxAttachmentBytes = 32U << 20U;

/** @brief A file added to the notes. */
struct Attachment {
  /** @brief Path below the notes directory. */
  std::string path;
  /** @brief Markdown that shows or links it from the note. */
  std::string markdown;
};

/** @brief Stores a file in the `assets` folder of the notes.
 * @param root Notes directory.
 * @param note_id Note that will link to the file.
 * @param name Preferred filename; folders and unusual characters are dropped.
 * @param bytes Contents.
 * @return Where it was stored, reusing a file with the same name and contents.
 * @throws std::invalid_argument if the note identifier is unsafe or the file is
 *         too large.
 * @throws std::runtime_error if the file cannot be written.
 */
Attachment SaveAttachment(const std::filesystem::path& root,
                          std::string_view note_id, std::string_view name,
                          std::string_view bytes);

/** @brief Finds the file a note links to.
 * @param root Notes directory.
 * @param note_id Note holding the link.
 * @param target Link as written.
 * @return The regular file, or an empty optional if it is absent, hidden,
 *         outside the notes or reached through a symbolic link.
 */
[[nodiscard]] std::optional<std::filesystem::path> LinkedFile(
    const std::filesystem::path& root, std::string_view note_id,
    std::string_view target);

/** @brief Adjusts links to attachments for a note that changes folder.
 * @param contents Note contents.
 * @param from Previous note identifier.
 * @param to New note identifier.
 * @return Contents whose links still reach the `assets` folder.
 */
[[nodiscard]] std::string RelinkAttachments(std::string contents,
                                            std::string_view from,
                                            std::string_view to);

}  // namespace mandua
