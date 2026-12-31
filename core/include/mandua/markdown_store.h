#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace mandua {

/** @brief Cheap description of a note file, used to detect changes. */
struct NoteStamp {
  /** @brief Note identifier. */
  std::string id;
  /** @brief Modification time. */
  std::filesystem::file_time_type modified;
  /** @brief Size in bytes. */
  std::uintmax_t size;
};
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
  [[nodiscard]] std::optional<std::string> Read(std::string_view id) const;

  /** @brief Replaces a note with the specified bytes, or creates it.
   * @param id Valid note identifier.
   * @param markdown Exact bytes to store.
   * @throws std::invalid_argument if the identifier is invalid.
   * @throws std::runtime_error if the note cannot be written.
   */
  void Save(std::string_view id, std::string_view markdown) const;

  /** @brief Replaces a note with a text that says the same, such as after
   * correcting its links, and keeps its date but for a millisecond.
   * @param id Note identifier.
   * @param markdown New contents.
   * @throws std::runtime_error if it cannot be written.
   */
  void Correct(std::string_view id, std::string_view markdown) const;

  /** @brief Lists the sorted identifiers of readable note filenames.
   * @return Valid identifiers corresponding to regular Markdown files.
   * @throws std::filesystem::filesystem_error on filesystem errors.
   */
  [[nodiscard]] std::vector<std::string> List() const;

  /** @brief Lists notes like List, with the state of each file.
   * @return Stamps sorted by identifier; files removed meanwhile are omitted.
   * @throws std::filesystem::filesystem_error on filesystem errors.
   */
  [[nodiscard]] std::vector<NoteStamp> Stamps() const;

  /** @brief Lists the folders holding nothing but hidden files.
   * @return Sorted paths; folders that only hold such folders are left out.
   * @throws std::filesystem::filesystem_error on filesystem errors.
   */
  [[nodiscard]] std::vector<std::string> EmptyFolders() const;

  /** @brief Creates a folder and the missing ones around it.
   * @param path Path following the rules of note identifiers.
   * @throws std::invalid_argument if the path is invalid or taken.
   * @throws std::filesystem::filesystem_error on filesystem errors.
   */
  void CreateFolder(std::string_view path) const;

  /** @brief Locates a folder, checking that no link leads to it.
   * @param path Path of the folder, which need not exist.
   * @return Its location.
   * @throws std::invalid_argument if the path is invalid.
   * @throws std::runtime_error if a part of it is not a folder.
   */
  [[nodiscard]] std::filesystem::path FolderPath(std::string_view path) const;

  /** @brief Removes a folder that holds nothing, hidden files included.
   * @param path Path of the folder.
   * @throws std::invalid_argument if it is invalid, absent or not empty.
   * @throws std::filesystem::filesystem_error on filesystem errors.
   */
  void RemoveFolder(std::string_view path) const;

  /** @brief Removes a note file.
   * @param id Valid note identifier.
   * @return True if the note was removed, false if it was absent.
   * @throws std::invalid_argument if the identifier is invalid.
   * @throws std::filesystem::filesystem_error on filesystem errors.
   */
  bool Remove(std::string_view id) const;

  /** @brief Renames a note, without replacing another one.
   * @param from Existing note identifier.
   * @param to New identifier; missing folders are created.
   * @throws std::invalid_argument if an identifier is invalid or `to` is taken.
   * @throws std::filesystem::filesystem_error if `from` cannot be moved.
   */
  void Rename(std::string_view from, std::string_view to) const;

 private:
  std::filesystem::path root_;
  [[nodiscard]] std::filesystem::path NotePath(std::string_view id) const;
};

}  // namespace mandua
