#pragma once

#include <cstddef>
#include <filesystem>
#include <functional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace mandua {

/** @brief In which order notes and folders are listed; see spec 0043. */
enum class NoteOrder {
  /** @brief By name, from A to Z. */
  kName,
  /** @brief By name, from Z to A. */
  kNameBackwards,
  /** @brief By last change, the newest first. */
  kNewest,
  /** @brief By last change, the oldest first. */
  kOldest,
};

/** @brief An order to choose. */
struct NoteOrderChoice {
  /** @brief The order. */
  NoteOrder order;
  /** @brief Its name in the settings. */
  const char* key;
  /** @brief What people read, in English. */
  const char* title;
};

/** @brief Every order, the usual one first. */
inline constexpr NoteOrderChoice kNoteOrders[] = {
    {NoteOrder::kName, "name", "Name, A to Z"},
    {NoteOrder::kNameBackwards, "name-backwards", "Name, Z to A"},
    {NoteOrder::kNewest, "newest", "Last changed, newest first"},
    {NoteOrder::kOldest, "oldest", "Last changed, oldest first"},
};

/** @brief Finds an order by its name in the settings.
 * @param key Name of it.
 * @return Its choice, or the usual one for an unknown name.
 */
[[nodiscard]] const NoteOrderChoice& NoteOrderOf(std::string_view key);

/** @brief Finds paths without copying them. */
struct PathHash {
  /** @brief Allows any kind of text. */
  using is_transparent = void;  // NOLINT(readability-identifier-naming)
  /** @brief Works out the hash of a path.
   * @param path Any text.
   * @return Its hash.
   */
  std::size_t operator()(std::string_view path) const {
    return std::hash<std::string_view>()(path);
  }
};

/** @brief When notes changed, by their identifiers. Folders are there too, by
 * their paths ending in `/`, with the date of their newest note. */
using NoteDates =
    std::unordered_map<std::string, std::filesystem::file_time_type, PathHash,
                       std::equal_to<>>;

/** @brief Dates folders by their newest notes.
 * @param dates Dates of notes, to which those of folders are added.
 */
void DateFolders(NoteDates& dates);

/** @brief Puts notes in order as a file tree, folders before notes.
 * @param ids Note identifiers, and empty folders ending in `/`.
 * @param order Order to follow.
 * @param dates Dates of the notes and folders; only used by those by change.
 */
void SortNotes(std::vector<std::string>& ids, NoteOrder order,
               const NoteDates& dates = {});

/** @brief Puts notes in order as if all were in the same folder.
 * @param ids Note identifiers.
 * @param order Order to follow.
 * @param dates Dates of the notes; only used by those by change.
 */
void SortWithoutFolders(std::vector<std::string>& ids, NoteOrder order,
                        const NoteDates& dates = {});

}  // namespace mandua
