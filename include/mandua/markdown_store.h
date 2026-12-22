#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace mandua {

/** @brief Stores notes as individual Markdown files in one directory.
 *
 * External changes are observed on subsequent operations. Concurrent writes to
 * the same note are not coordinated; callers must serialize them.
 */
class MarkdownStore {
 public:
  /** @brief Opens or creates the directory containing the notes.
   * @param root Directory in which note files are stored.
   * @throws std::filesystem::filesystem_error on filesystem errors.
   */
  explicit MarkdownStore(std::filesystem::path root);

  /** @brief Reads the exact contents of a note.
   * @param id Identifier containing only ASCII letters, digits, `_`, or `-`.
   * @return Contents, or an empty optional if the note does not exist.
   * @throws std::invalid_argument if the identifier is invalid.
   * @throws std::runtime_error if a note cannot be read.
   */
  [[nodiscard]] std::optional<std::string> read(std::string_view id) const;

  /** @brief Replaces a note with the specified bytes, or creates it.
   * @param id Valid note identifier.
   * @param markdown Exact bytes to store.
   * @throws std::invalid_argument if the identifier is invalid.
   * @throws std::runtime_error if the note cannot be written.
   */
  void save(std::string_view id, std::string_view markdown) const;

  /** @brief Lists the sorted identifiers of readable note filenames.
   * @return Valid identifiers corresponding to regular Markdown files.
   * @throws std::filesystem::filesystem_error on filesystem errors.
   */
  [[nodiscard]] std::vector<std::string> list() const;

  /** @brief Removes a note file.
   * @param id Valid note identifier.
   * @return True if the note was removed, false if it was absent.
   * @throws std::invalid_argument if the identifier is invalid.
   * @throws std::filesystem::filesystem_error on filesystem errors.
   */
  bool remove(std::string_view id) const;

 private:
  std::filesystem::path root_;
  [[nodiscard]] std::filesystem::path note_path(std::string_view id) const;
};

}  // namespace mandua
